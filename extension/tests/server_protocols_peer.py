"""Integration matrix for bin/king-webserver; isolated CLI, verified TLS peers."""
import asyncio
import contextlib
import os
from pathlib import Path
import select
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import time

from aioquic.asyncio import connect
from aioquic.h3.connection import H3_ALPN
from aioquic.quic.configuration import QuicConfiguration
from http3_multiplex_peer import Peer

ROOT = Path(__file__).resolve().parents[2]


def client_tls(cert=None):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    if cert is None:
        ctx.load_default_certs(ssl.Purpose.SERVER_AUTH)
    else:
        ctx.load_verify_locations(cafile=str(cert))
    return ctx


async def h3(port, cert):
    cfg = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN, server_name="localhost")
    cfg.load_verify_locations(str(cert))
    async with connect("127.0.0.1", port, configuration=cfg, create_protocol=Peer) as peer:
        reply = peer.replies[peer.begin(b"native", b"body")]
        await asyncio.wait_for(reply.finished, 4)
        assert reply.headers[b":status"] == b"201" and reply.body == b"http/3 /native body", reply
        return reply.headers[b"x-worker"]


def tcp(port, cert, version):
    cmd = ['/usr/bin/curl', '--noproxy', '*', '--tlsv1.3', '--silent', '--show-error', '--max-time', '6',
           '--cacert', str(cert), '--resolve', f'localhost:{port}:127.0.0.1', '--http' + version,
           '-i', '--data-binary', 'payload', f'https://localhost:{port}/via?x=1']
    return subprocess.run(cmd, capture_output=True)


def native_tcp_sessions(port, cert):
    from h2.config import H2Configuration
    from h2.connection import H2Connection
    from h2.events import DataReceived, StreamEnded, ResponseReceived

    ctx = client_tls(cert)
    ctx.set_alpn_protocols(['http/1.1'])
    with socket.create_connection(('127.0.0.1', port), 3) as raw:
        with ctx.wrap_socket(raw, server_hostname='localhost') as tls:
            # Pipeline a chunked body and a second request in one TLS write.
            tls.sendall(b'POST /one HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n'
                        b'3\r\none\r\n0\r\n\r\nGET /two HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n')
            body = bytearray()
            while chunk := tls.recv(16384):
                body.extend(chunk)
            assert body.count(b'HTTP/1.1 201') == 2, body
            assert b'http/1.1 /one oneHTTP/1.1' in body and body.endswith(b'http/1.1 /two '), body

    ctx.set_alpn_protocols(['h2'])
    with socket.create_connection(('127.0.0.1', port), 3) as raw:
        with ctx.wrap_socket(raw, server_hostname='localhost') as tls:
            h2 = H2Connection(config=H2Configuration(client_side=True, normalize_outbound_headers=False))
            h2.initiate_connection()
            for sid, name in [(1, 'held'), (3, 'fast'), (5, 'cancel')]:
                h2.send_headers(sid, [(':method', 'POST'), (':scheme', 'https'),
                                      (':authority', 'localhost'), (':path', '/' + name),
                                      ('cookie', 'consent=no'), ('cookie', 'session=test')], end_stream=(sid == 3))
            h2.reset_stream(5)
            tls.sendall(h2.data_to_send())
            bodies = {1: bytearray(), 3: bytearray()}
            finished = []
            while len(finished) < 2:
                chunk = tls.recv(65536)
                assert chunk, finished
                for event in h2.receive_data(chunk):
                    if isinstance(event, DataReceived):
                        bodies[event.stream_id].extend(event.data)
                        h2.acknowledge_received_data(event.flow_controlled_length, event.stream_id)
                    elif isinstance(event, ResponseReceived):
                        assert dict(event.headers)[b':status'] == b'201'
                    elif isinstance(event, StreamEnded):
                        finished.append(event.stream_id)
                        if event.stream_id == 3:
                            h2.send_data(1, b'payload', end_stream=True)
                tls.sendall(h2.data_to_send())
            assert finished == [3, 1], finished
            assert bodies == {1: b'http/2 /held payload', 3: b'http/2 /fast '}, bodies


def exercise(directory):
    cert = directory / 'cert.pem'
    key = directory / 'key.pem'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost',
                    '-keyout', str(key), '-out', str(cert)], check=True, capture_output=True)
    env = dict(os.environ, PHPRC=str(directory / 'php.ini'), PHP_INI_SCAN_DIR='')
    module = os.environ.get('KING_TEST_SERVER_MODULE', ROOT / 'extension/modules/king.so')
    base_ini = (f'extension="{module}"\nking.cluster_workers=1\n'
                f'king.tls_default_cert_file="{cert}"\nking.tls_default_key_file="{key}"\n'
                f'king.tls_default_ca_file="{cert}"\nking.security_allow_config_override=1\n')
    handler = directory / 'handler.php'
    handler.write_text("""<?php return static function ($r) {
        if (in_array($r['uri'], ['/held', '/fast'], true) && ($r['headers']['cookie'] ?? null) !== 'consent=no; session=test') {
            return ['status' => 400, 'body' => 'split cookies'];
        }
        return ['status' => 201, 'headers' => ['x-worker' => (string)getmypid(), 'x-authority' => $r['authority']],
            'body' => $r['protocol'].' '.$r['uri'].' '.$r['body']];
    };""")
    config = directory / 'config.php'
    config.write_text("<?php return new King\\Config(['tcp.server_http2_fallback' => true]);")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    command = [sys.argv[1], str(ROOT / 'bin/king-webserver'), '127.0.0.1', str(port), 'localhost', str(handler)]
    for h1, h2 in [(False, False), (False, True), (True, False), (True, True)]:
        ini = base_ini + f'king.tcp_server_http1_fallback={int(h1)}\nking.http_advertise_h3_alt_svc={int(h2)}\n'
        (directory / 'php.ini').write_text(ini)
        invocation = command + ([str(config)] if h2 else [])
        unsupported = (h1 and env['KING_TEST_SERVER_H1'] == '0') or (h2 and env['KING_TEST_SERVER_H2'] == '0')
        if unsupported:
            result = subprocess.run(invocation, env=env, capture_output=True, timeout=6)
            assert result.returncode != 0 and b'READY' not in result.stdout and b'requires a King build' in result.stderr, result
            continue
        with (directory / 'stderr').open('w+') as log:
            proc = subprocess.Popen(invocation, env=env, stdout=subprocess.PIPE,
                                    stderr=log, start_new_session=True)
            try:
                assert select.select([proc.stdout], [], [], 12)[0] and proc.stdout.readline() == b'READY\n', 'startup failed'
                worker = asyncio.run(asyncio.wait_for(h3(port, cert), 6))
                if not (h1 or h2):
                    with socket.socket() as sock:
                        assert sock.connect_ex(('127.0.0.1', port)) != 0
                else:
                    with socket.create_connection(('127.0.0.1', port), 2) as raw:
                        try:
                            with client_tls().wrap_socket(raw, server_hostname='localhost'):
                                raise AssertionError('untrusted certificate accepted')
                        except ssl.SSLCertVerificationError:
                            pass
                    for enabled, version in [(h1, '1.1'), (h2, '2')]:
                        ctx = client_tls(cert)
                        ctx.set_alpn_protocols(['h2' if version == '2' else 'http/1.1'])
                        try:
                            with socket.create_connection(('127.0.0.1', port), 2) as raw:
                                with ctx.wrap_socket(raw, server_hostname='localhost') as tls:
                                    selected = tls.selected_alpn_protocol()
                                    assert enabled == (selected == ('h2' if version == '2' else 'http/1.1'))
                        except ssl.SSLError:
                            assert not enabled
                        if enabled:
                            result = tcp(port, cert, version)
                            assert result.returncode == 0 and result.stdout.startswith(f'HTTP/{version} 201'.encode()), (result.stdout, result.stderr)
                            assert result.stdout.endswith(f'http/{version} /via?x=1 payload'.encode()), result.stdout
                            headers = result.stdout.lower()
                            assert b'x-worker: ' + worker in headers, headers
                            assert f'x-authority: localhost:{port}'.encode() in headers, headers
                            assert (f'alt-svc: h3=":{port}"'.encode() in headers) == h2, headers
                    payload = bytes(range(256)) * 1024
                    for enabled, version in [(h1, '1.1'), (h2, '2')]:
                        if enabled:
                            result = subprocess.run(['/usr/bin/curl', '--noproxy', '*', '--tlsv1.3', '--silent', '--show-error',
                                '--max-time', '6', '--http' + version, '--cacert', str(cert),
                                '--resolve', f'localhost:{port}:127.0.0.1', '--data-binary', '@-',
                                f'https://localhost:{port}/large'], input=payload, capture_output=True)
                            assert result.returncode == 0 and result.stdout == f'http/{version} /large '.encode() + payload, (
                                version, result.returncode, len(result.stdout), result.stderr)
                    if h2 and not h1:
                        assert not tcp(port, cert, '1.1').stdout.startswith(b'HTTP/1.1 201')
                if h1 and h2:
                    native_tcp_sessions(port, cert)
                if sys.platform == 'linux':
                    # The network process owns both sockets; its only child is the application worker.
                    children = Path(f'/proc/{proc.pid}/task/{proc.pid}/children').read_text().split()
                    assert children == [worker.decode()], children
                if h1 and not h2 and sys.platform == 'linux':
                    proc.kill()
                    proc.wait(3)
                    deadline = time.monotonic() + 5
                    while True:
                        with socket.socket() as test:
                            if test.connect_ex(('127.0.0.1', port)) != 0:
                                break
                        assert time.monotonic() < deadline, 'TCP port still open after supervisor termination'
                        time.sleep(.025)
                else:
                    proc.terminate()
                    assert proc.wait(7) == 0
            except BaseException:
                log.seek(0)
                print(log.read(), file=sys.stderr)
                raise
            finally:
                with contextlib.suppress(ProcessLookupError):
                    os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()

    for settings, changes in [
        ('king.tcp_server_http2_fallback=1\nking.http2_enable=0', {}),
        ('king.tcp_server_http1_fallback=1\nking.tcp_enable=0', {}),
    ]:
        (directory / 'php.ini').write_text(base_ini + settings + '\n')
        run = subprocess.run(command, env=dict(env, **changes), capture_output=True, timeout=14)
        assert run.returncode != 0 and b'READY' not in run.stdout, run

    (directory / 'php.ini').write_text(base_ini + 'king.tcp_server_http1_fallback=1\n')
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as occupied_udp:
        occupied_udp.bind(('127.0.0.1', port))
        run = subprocess.run(command, env=env, capture_output=True, timeout=14)
        assert run.returncode != 0 and b'READY' not in run.stdout, run
        with socket.socket() as test:
            assert test.connect_ex(('127.0.0.1', port)) != 0

    # A required listener cannot bind: no readiness, no orphaned UDP socket.
    with socket.socket() as occupied:
        occupied.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        occupied.bind(('127.0.0.1', port))
        occupied.listen()
        run = subprocess.run(command, env=env, capture_output=True, timeout=14)
        assert run.returncode != 0 and b'READY' not in run.stdout, run
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.bind(('127.0.0.1', port))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as work:
        exercise(Path(work))
    print('OK')
