"""Run an independent wire client against each native King protocol and policy."""
import json
import os
from pathlib import Path
import select
import signal
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def exercise(directory):
    cert, key = directory / "cert.pem", directory / "key.pem"
    subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt",
                    "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1",
                    "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
                    "-keyout", str(key), "-out", str(cert)], capture_output=True, check=True)
    env = dict(os.environ, PHPRC=str(directory / "php.ini"), PHP_INI_SCAN_DIR="", KING_SERVER_METRICS_SOCKET=str(directory / "metrics.sock"))
    handler, calls = directory / "handler.php", directory / "calls"
    calls.touch()
    env["KING_TEST_HANDLER_CALLS"] = str(calls)
    handler.write_text("""<?php return static function ($request) {
        file_put_contents(getenv('KING_TEST_HANDLER_CALLS'), $request['protocol']."\\n", FILE_APPEND | LOCK_EX);
        return ['body' => $request['protocol']];
    };""")
    module = env.get("KING_TEST_SERVER_MODULE", ROOT / "extension/modules/king.so")
    ini = (f'extension="{module}"\nking.cluster_workers=1\nking.tls_enable_early_data=1\nking.security_allow_config_override=1\n'
           f'king.tls_default_cert_file="{cert}"\nking.tls_default_key_file="{key}"\n'
           f'king.tcp_server_http1_fallback=1\nking.tcp_server_http2_fallback=1\n')
    with socket.socket() as reserve:
        reserve.bind(("127.0.0.1", 0))
        port = reserve.getsockname()[1]
    command = [sys.argv[1], str(ROOT / "bin/king-webserver"), "127.0.0.1", str(port),
               "localhost", str(handler)]
    config = directory / "config.php"
    config.write_text("<?php return new King\\Config(['tls.server_pqc_policy'=>'preferred']);")
    for policy, extra, args in [("typo", "", []), ("required", "", [str(config)]),
                                ("disabled", "king.tls_curves=X25519MLKEM768\n", []),
                                ("disabled", "", []), ("preferred", "", []), ("required", "", [])]:
        (directory / "php.ini").write_text(ini + f"king.tls_server_pqc_policy={policy}\n" + extra)
        with (directory / "server.log").open("w+") as log:
            proc = subprocess.Popen(command + args, env=env, stdout=subprocess.PIPE,
                                    stderr=log, start_new_session=True)
            try:
                if policy == "typo" or extra or args:
                    output, _ = proc.communicate(timeout=6)
                    assert proc.returncode != 0 and b"READY" not in output, (policy, extra, args)
                    continue
                assert select.select([proc.stdout], [], [], 12)[0] and proc.stdout.readline() == b"READY\n"
                for proto, version, body in [("h3", "1", "http/3"), ("h3", "2", "http/3"),
                                              ("h2", "", "http/2"), ("http/1.1", "", "http/1.1")]:
                    for offer in ["classic", "hybrid", "both"]:
                        before = calls.stat().st_size
                        run = subprocess.run([env["KING_TEST_PQC_PEER"], f"127.0.0.1:{port}",
                                              str(cert), proto, offer, "fresh" if policy == "required" else "tickets"],
                                             env=dict(env, KING_TEST_QUIC_VERSION=version), timeout=12, capture_output=True)
                        case = (policy, proto, version, offer, run.stdout, run.stderr)
                        if (policy, offer) in [("disabled", "hybrid"), ("required", "classic")]:
                            assert run.returncode != 0 and not run.stdout and calls.stat().st_size == before, case
                            assert (b"TLS alert" in run.stderr if proto == "h3" else
                                    b"EOF" in run.stderr or b"handshake failure" in run.stderr), case
                            continue
                        assert run.returncode == 0, case
                        results = [json.loads(row) for row in run.stdout.splitlines()]
                        assert len(results) == 2 and not results[0]["Resumed"], case
                        assert calls.stat().st_size == before + 2 * len(body + "\n"), case
                        hybrid = policy != "disabled" and offer != "classic"
                        for r in results:
                            assert r["Body"] == body and r["ALPN"] == proto and r["Auth"] == "ECDSA", case
                            assert r["Group"] == (0x11ec if hybrid else 29) and not r["Early"], case
                        if policy == "required":
                            assert not results[1]["Resumed"], case
                        else:
                            assert results[1]["Resumed"], case
                with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as receiver:
                    receiver.bind(env["KING_SERVER_METRICS_SOCKET"])
                    try:
                        receiver.settimeout(3)
                        # Stall this isolated network process for more than two heartbeat periods.
                        proc.send_signal(signal.SIGSTOP)
                        os.waitpid(proc.pid, os.WUNTRACED)
                        time.sleep(.6)
                        proc.send_signal(signal.SIGCONT)
                        time.sleep(.05)
                        proc.send_signal(signal.SIGUSR1)
                        metrics = json.loads(receiver.recv(65536))
                    finally:
                        os.unlink(env["KING_SERVER_METRICS_SOCKET"])
                assert metrics["king.server.tls.hybrid_available"] == 1
                assert metrics["king.server.queue_wait_ms"] >= 0 and metrics["king.server.loop_lag_ms"] >= 250
                for transport in ["quic", "tcp"]:
                    prefix = f"king.server.tls.{transport}.{policy}."
                    expected = {}
                    for offer in ["classic", "hybrid", "both"]:
                        if (policy, offer) in [("disabled", "hybrid"), ("required", "classic")]:
                            expected["handshake_fatal_alert"] = 2
                            continue
                        group = "X25519MLKEM768" if policy != "disabled" and offer != "classic" else "X25519"
                        for kind in ["full", "full" if policy == "required" else "resumption_psk"]:
                            key = f"{group}.{kind}"
                            expected[key] = expected.get(key, 0) + 2
                            if kind == "full":
                                sig = "certificate_verify.ecdsa_secp256r1_sha256"
                                expected[sig] = expected.get(sig, 0) + 2
                    if policy == "preferred":
                        expected["classical_fallback"] = 4
                    observed = {k[len(prefix):]:v for k,v in metrics.items() if k.startswith(prefix)}
                    assert observed == expected, (observed, expected)
            except BaseException:
                log.seek(0)
                print(log.read()[-1500:], file=sys.stderr)
                raise
            finally:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGTERM)
                    try:
                        proc.wait(3)
                    except subprocess.TimeoutExpired:
                        os.killpg(proc.pid, signal.SIGKILL)
                        proc.wait(3)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp))
    print("OK")
