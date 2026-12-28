"""Loopback-only TLS/authority checks through real King PHP workers."""
import hashlib
import http.client
import time
import json
import os
from pathlib import Path
import signal
import socket
import ssl
import subprocess as sp
import sys
import tempfile

def exercise_listener(port, cert):
    """Hold idle TLS peers while traffic moves between slots and bursts."""
    ctx = ssl.create_default_context(cafile=str(cert))
    ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    ctx.set_alpn_protocols(["http/1.1"])
    request = f"GET / HTTP/1.1\r\nHost: one.test:{port}\r\n\r\n".encode()

    def connect():
        sock = socket.create_connection(("127.0.0.1", port), timeout=5)
        return ctx.wrap_socket(sock, server_hostname="one.test")

    def receive(sock):
        with http.client.HTTPResponse(sock) as response:
            response.begin()
            assert response.status == 200 and not response.will_close
            assert response.read() == f"127.0.0.1 one.test:{port}".encode()

    peers = []
    try:
        for _ in range(40):
            peers.append(connect())
        for i in range(48):
            peer = peers[i % len(peers)]
            peer.sendall(request)
            receive(peer)
        # Exercise a regular file while the socket set is still sparse.
        data = bytes(range(256)) * 1024
        (cert.parent / "content").write_bytes(data)
        peers[0].sendall(request.replace(b"GET / ", b"GET /file "))
        with http.client.HTTPResponse(peers[0]) as response:
            response.begin()
            assert response.status == 200 and response.read() == data
        for peer in peers:
            peer.sendall(request)
        for peer in peers:
            receive(peer)
        for i in (0, 19, 39):
            peers[i].close()
            peers[i] = connect()
            peers[i].sendall(request)
            receive(peers[i])
    finally:
        for peer in peers:
            peer.close()


root = Path(__file__).resolve().parents[2]
php = sys.argv[1]
if len(sys.argv) == 3:
    root = Path(sys.argv[2]).resolve(strict=True)
    module = root / "modules/king.so"
    os.environ["KING_LSQUIC_LIBRARY"] = str(root / "runtime/liblsquic.so")
else:
    module = root / "extension/modules/king.so"
with tempfile.TemporaryDirectory() as path:
    tmp = Path(path)
    def issue_cert(name):
        sp.run(["openssl", "req", "-x509", "-nodes", "-newkey", "ec",
                "-pkeyopt", "ec_paramgen_curve:prime256v1", "-days", "1",
                "-subj", f"/CN={name}.test", "-addext",
                f"subjectAltName=DNS:{name}.test,DNS:www.{name}.test",
                "-keyout", f"{name}.key", "-out", f"{name}.crt"],
               cwd=tmp, check=True, stderr=sp.PIPE)
    for name in ("one", "two"):
        issue_cert(name)
    ini = tmp / "php.ini"
    ini.write_text(f"""extension={module}
king.tls_default_cert_file={tmp}/one.crt
king.tls_default_key_file={tmp}/one.key
king.tcp_server_http2_fallback=1
king.tcp_server_http1_fallback=1
king.tcp_enable=1
king.http2_enable=1
king.cluster_workers=2
display_errors=0
log_errors=1
""")
    (tmp / "handler.php").write_text("""<?php
return static function(array $request):array {
    if ($request['uri'] === '/file') return ['body_stream'=>fopen(__DIR__.'/content', 'rb')];
    if ($request['uri'] === '/partial' || $request['uri'] === '/overshoot') {
        $fp = fopen(__DIR__.'/content', 'rb');
        fseek($fp, 135);
        return ['body_stream'=>$fp, 'raw_length'=>$request['uri']==='/partial' ? 1000001 : 9000000];
    }
    if ($request['uri'] === '/wrong') return ['body_stream'=>fopen('php://memory', 'rb')];
    if ($request['uri'] === '/ws' && !empty($request['websocket'])) {
        return ['websocket_socket'=>stream_socket_client('tcp://127.0.0.1:'.getenv('TEST_SOURCE_PORT'))];
    }
    if ($request['uri'] === '/bounded') {
        return ['raw_length'=>5, 'raw_socket'=>stream_socket_client('tcp://127.0.0.1:'.getenv('TEST_SOURCE_PORT'))];
    }
    if ($request['uri'] === '/events') {
        $conn = stream_socket_client('tcp://127.0.0.1:'.getenv('TEST_SOURCE_PORT'));
        return ['headers'=>['Content-Type'=>'text/event-stream'], 'raw_socket'=>$conn];
    }
    if ($request['uri'] === '/upload') {
        $path = $request['body_file'] ?? null;
        if (!$path || $request['body'] !== '' || (fileperms($path) & 0777) !== 0600) return ['status'=>500];
        return ['body'=>$request['body_length'].' '.hash_file('sha256', $path)];
    }
    if ($request['uri'] === '/invalid') return ['headers'=>['Set-Cookie'=>['first', "bad\\r\\nline"]]];
    return ['headers'=>['Set-Cookie'=>['a=1; Path=/', 'b=2; HttpOnly']], 'body'=>$request['remote_addr'].' '.$request['authority']];
};
""")
    hosts = {"www.one.test": None, "two.test": {
        "cert": str(tmp / "two.crt"), "key": str(tmp / "two.key")}}
    config = tmp / "hosts.json"
    config.write_text(json.dumps(hosts))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    command = [php, str(root / "bin/king-webserver"), "127.0.0.1", str(port),
               "one.test", str(tmp / "handler.php")]
    env = dict(os.environ, PHPRC=str(ini), PHP_INI_SCAN_DIR="", KING_SERVER_TCP_HOSTS=str(config))
    spool = tmp / 'uploads'
    spool.mkdir(mode=0o700)
    env['KING_SERVER_TCP_BODY_DIR'] = str(spool)
    upstream = socket.socket()
    upstream.bind(("127.0.0.1", 0))
    upstream.listen()
    upstream.settimeout(4)
    env["TEST_SOURCE_PORT"] = str(upstream.getsockname()[1])
    # A separate WebTransport service already owns this UDP port.
    video = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    video.bind(("127.0.0.1", port))
    env["KING_SERVER_TCP_ONLY"] = "1"
    proc = sp.Popen(command, env=env, stdout=sp.PIPE, stderr=sp.PIPE)
    try:
        assert proc.stdout.readline() == b"READY\n"
        exercise_listener(port, tmp / "one.crt")
        for protocol in ("--http1.1", "--http2"):
            for name in ("one.test", "www.one.test", "two.test"):
                args = ["/usr/bin/curl", "--noproxy", "*", "--max-time", "5", "-sS", protocol,
                        "--resolve", f"{name}:{port}:127.0.0.1", "--cacert",
                        str(tmp / ("two.crt" if name == "two.test" else "one.crt")),
                        "-w", "|%{http_code}|%{http_version}", f"https://{name}:{port}/"]
                version = "2" if protocol == "--http2" else "1.1"
                body = sp.check_output(args, text=True)
                assert body == f"127.0.0.1 {name}:{port}|200|{version}", body
                response = sp.check_output(args + ["-D", "-", "-o", "/dev/null"], text=True).lower()
                assert response.count("set-cookie:") == 2, response
                assert "set-cookie: a=1; path=/" in response and "set-cookie: b=2; httponly" in response
                bad = sp.check_output(args[:-1] + [args[-1] + "invalid"], text=True)
                assert f"|500|{version}" in bad, bad
                other = "one.test" if name == "two.test" else "two.test"
                cross = sp.check_output(args + ["-H", "Host: " + other], text=True)
                assert f"|421|{version}" in cross, cross
            data = bytes(range(256)) * 20481
            (tmp / "content").write_bytes(data)
            download = args[:-1] + [args[-1] + "file"]
            assert sp.check_output(download) == data + f"|200|{version}".encode()
            assert b"|500|" in sp.check_output(args[:-1] + [args[-1] + "wrong"])
            assert sp.check_output(args[:-1] + [args[-1] + "partial"]) == data[135:1000136] + f"|200|{version}".encode()
            assert b"|500|" in sp.check_output(args[:-1] + [args[-1] + "overshoot"])
            for payload in [b"helloextra", b"hi"]:
                client = sp.Popen(args[:-1] + [args[-1] + "bounded"], stdout=sp.PIPE, stderr=sp.PIPE)
                conn, _ = upstream.accept()
                conn.sendall(payload)
                conn.close()
                received, err = client.communicate(timeout=5)
                if len(payload) >= 5:
                    assert received == b"hello" + f"|200|{version}".encode() and client.returncode == 0, (received,err)
                else:
                    assert client.returncode != 0, (received,err)
            live = []
            for _ in range(3):
                client = sp.Popen(args[:-1] + ["-N", args[-1] + "events"], stdout=sp.PIPE)
                conn, _ = upstream.accept()
                conn.sendall(b"data: start\n\n")
                assert client.stdout.read(13) == b"data: start\n\n"
                live.append((client, conn))
            assert sp.check_output(download) == data + f"|200|{version}".encode()
            for client, conn in live:
                conn.sendall(b"data: end\n\n")
                conn.close()
                assert client.stdout.read() == b"data: end\n\n" + f"|200|{version}".encode()
                assert client.wait(timeout=3) == 0
            upload = args[:-1] + [args[-1] + "upload", "--data-binary", "@-"]
            headers = ["-H", "Expect: 100-continue"] if version == "1.1" else []
            result = sp.check_output(upload + headers, input=data).decode()
            expected = f"{len(data)} {hashlib.sha256(data).hexdigest()}|200|{version}"
            assert result == expected, result
            if version == "1.1":
                result = sp.check_output(upload + ["-H", "Transfer-Encoding: chunked"], input=data).decode()
                assert result == expected, result
                result = sp.check_output(upload + headers + ["-H", "Content-Length: 134217729"], input=b"x")
                assert b"|413|1.1" in result, result
            for _ in range(100):
                if not list(spool.iterdir()):
                    break
                time.sleep(.01)
            assert not list(spool.iterdir())
        ctx = ssl.create_default_context(cafile=str(tmp / "one.crt"))
        ctx.minimum_version = ssl.TLSVersion.TLSv1_3
        ctx.set_alpn_protocols(["http/1.1"])
        with ctx.wrap_socket(socket.create_connection(("127.0.0.1", port), timeout=3),
                             server_hostname="one.test") as ws:
            ws.sendall(b"GET /ws HTTP/1.1\r\nHost: one.test\r\nConnection: Upgrade\r\n"
                       b"Upgrade: websocket\r\nSec-WebSocket-Version: 13\r\n"
                       b"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n")
            response = ws.recv(4096)
            assert response.startswith(b"HTTP/1.1 101 "), response
            assert b"Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" in response
            conn, _ = upstream.accept()
            with conn:
                conn.settimeout(3)
                config.write_text(json.dumps({"two.test": None}))
                proc.send_signal(signal.SIGHUP)
                assert b"reload rejected" in proc.stderr.readline()
                assert sp.check_output(args, text=True) == f"127.0.0.1 {name}:{port}|200|{version}"
                config.write_text(json.dumps(hosts))
                issue_cert("two")
                proc.send_signal(signal.SIGHUP)
                assert b"certificates reloaded" in proc.stderr.readline()
                assert sp.check_output(args, text=True) == f"127.0.0.1 {name}:{port}|200|{version}"
                frame = bytes.fromhex("818537fa213d7f9f4d5158")
                ws.sendall(frame)
                assert conn.recv(100) == frame
                conn.sendall(b"\x81\x05Hello")
                assert ws.recv(100) == b"\x81\x05Hello"
                ws.sendall(bytes.fromhex("898001020304"))
                assert conn.recv(100) == bytes.fromhex("898001020304")
                conn.sendall(b"\x8a\x00")
                assert ws.recv(100) == b"\x8a\x00"
        with ctx.wrap_socket(socket.create_connection(("127.0.0.1", port), timeout=3),
                             server_hostname="one.test") as client:
            client.sendall(b"POST /upload HTTP/1.1\r\nHost: one.test\r\nContent-Length: 9000000\r\n\r\n" + data)
            for _ in range(100):
                if list(spool.iterdir()):
                    break
                time.sleep(.01)
            assert len(list(spool.iterdir())) == 1
        for _ in range(100):
            if not list(spool.iterdir()):
                break
            time.sleep(.01)
        assert not list(spool.iterdir())
    finally:
        video.close()
        upstream.close()
        proc.terminate()
        rc = proc.wait(timeout=5)
        assert rc == 0, (rc, proc.stderr.read()[:300])
    for invalid in ({"two.test": None}, {"one.test": None}, {"*.test": None},
                    {"www.one.test": None, "WWW.one.test": None}):
        config.write_text(json.dumps(invalid))
        failed = sp.run(command, env=env, capture_output=True, timeout=5)
        assert failed.returncode == 1 and b"READY" not in failed.stdout
    config.write_text(json.dumps(hosts))
    spool.chmod(0o755)
    failed = sp.run(command, env=env, capture_output=True, timeout=5)
    assert failed.returncode == 1 and b"READY" not in failed.stdout
print("OK")
