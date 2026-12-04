"""One-core, randomized loopback HTTP/2 and HTTP/3 comparison on Linux."""

import argparse
import base64
import csv
import hashlib
import json
import os
import random
import signal
import socket
import subprocess as sp
import tempfile
from contextlib import ExitStack
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LOOP = "127.0.0.1"


def invoke(cmd, **kwargs):
    return sp.check_output(list(map(str, cmd)), **kwargs)


def port():
    with socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp:
        tcp.bind((LOOP, 0))
        candidate = tcp.getsockname()[1]
        udp.bind((LOOP, candidate))
        return candidate


def process_tree(pid):
    """Children (PHP worker, nginx worker) count towards the server budget."""
    p = Path("/proc") / str(pid)
    children = (p / "task" / str(pid) / "children").read_text().split()
    return [p] + [part for child in children for part in process_tree(int(child))]


def usage(pid):
    ticks = rss = 0
    for p in process_tree(pid):
        stat = (p / "stat").read_text().rsplit(")", 1)[1].split()
        ticks += int(stat[11]) + int(stat[12])
        rss += int(stat[21])
    return ticks / os.sysconf("SC_CLK_TCK"), rss * os.sysconf("SC_PAGE_SIZE") / 1048576


def start(stack, work, name, cmd, cpu, env=None):
    log = stack.enter_context((work / (name + ".log")).open("wb"))
    p = sp.Popen(
        ["taskset", "-c", str(cpu), *map(str, cmd)],
        env=env,
        stdout=log,
        stderr=sp.STDOUT,
        start_new_session=True,
    )

    def stop():
        if p.poll() is None:
            os.killpg(p.pid, signal.SIGTERM)
            try:
                p.wait(4)
            except sp.TimeoutExpired:
                os.killpg(p.pid, signal.SIGKILL)
                p.wait()

    stack.callback(stop)
    return p.pid


def container(stack, work, cpu, image, exe, args):
    cid = invoke(
        [
            "docker",
            "run",
            "-d",
            "--network",
            "host",
            "--cpuset-cpus",
            cpu,
            "-v",
            f"{work}:/bench:ro",
            "-e",
            "GOMAXPROCS=1",
            "--entrypoint",
            exe,
            image,
            *args,
        ],
        text=True,
    ).strip()
    stack.callback(
        lambda: sp.run(["docker", "rm", "-fv", cid], stdout=sp.DEVNULL, check=False)
    )
    return int(invoke(["docker", "inspect", "-f", "{{.State.Pid}}", cid], text=True))


def browser(work, binary, king_port):
    pub = invoke(["openssl", "x509", "-in", work / "cert.pem", "-pubkey", "-noout"])
    pin = base64.b64encode(
        hashlib.sha256(
            invoke(["openssl", "pkey", "-pubin", "-outform", "DER"], input=pub)
        ).digest()
    ).decode()
    for expected, flags in [
        (
            "http/3",
            ["--enable-quic", f"--origin-to-force-quic-on=localhost:{king_port}"],
        ),
        ("http/2", ["--disable-quic"]),
        ("http/1.1", ["--disable-quic", "--disable-http2"]),
    ]:
        with tempfile.TemporaryDirectory(dir=work) as profile:
            page = invoke(
                [
                    binary,
                    "--headless",
                    "--disable-gpu",
                    "--disable-background-networking",
                    "--host-resolver-rules=MAP localhost 127.0.0.1",
                    "--no-proxy-server",
                    f"--user-data-dir={profile}",
                    f"--ignore-certificate-errors-spki-list={pin}",
                    *flags,
                    "--dump-dom",
                    f"https://localhost:{king_port}/browser",
                ],
                text=True,
                timeout=15,
            )
            if f"<p>King browser via {expected}</p>" not in page:
                raise RuntimeError(
                    f"{expected} browser interoperability failed: {page[:500]}"
                )
            print("Chromium OK", expected, flush=True)


def run(a, work, stack):
    cert, key = work / "cert.pem", work / "key.pem"
    invoke(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "ec",
            "-pkeyopt",
            "ec_paramgen_curve:prime256v1",
            "-nodes",
            "-days",
            "1",
            "-subj",
            "/CN=localhost",
            "-addext",
            "subjectAltName=DNS:localhost",
            "-keyout",
            key,
            "-out",
            cert,
        ],
        stderr=sp.DEVNULL,
    )
    names = ["king", "go", "node", "caddy", "nginx"]
    ports = {n: port() for n in names}
    if a.wait:
        ports["king4"] = port()
    if len(set(ports.values())) != len(ports):
        raise RuntimeError("port collision")
    env = dict(os.environ, GOMAXPROCS="1")
    pids = {}

    def start_king(name, workers):
        ini = work / (name + ".ini")
        ini.write_text(
            f'extension="{ROOT}/extension/modules/king.so"\nking.cluster_workers={workers}\n'
            f'king.tls_default_cert_file="{cert}"\nking.tls_default_key_file="{key}"\n'
            "king.tls_server_pqc_policy=preferred\nking.tcp_server_http2_fallback=1\nking.tcp_server_http1_fallback=1\n"
        )
        pids[name] = start(
            stack,
            work,
            name,
            [
                a.php,
                ROOT / "bin/king-webserver",
                LOOP,
                ports[name],
                "localhost",
                HERE / "handler.php",
            ],
            a.cpu,
            dict(env, PHPRC=str(ini), PHP_INI_SCAN_DIR=""),
        )

    start_king("king", 1)
    if a.wait:
        start_king("king4", 4)
    pids["go"] = start(
        stack,
        work,
        "go",
        [a.bin, "-mode", "serve", "-port", ports["go"], "-cert", cert, "-key", key],
        a.cpu,
        env,
    )
    pids["node"] = start(
        stack,
        work,
        "node",
        ["node", HERE / "node.cjs", ports["node"], cert, key],
        a.cpu,
        env,
    )
    public = work / "public"
    public.mkdir()
    (public / "small").write_bytes(b"K" * 64)
    (public / "large").write_bytes(b"L" * 16384)
    (work / "Caddyfile").write_text(
        """{
    admin off
    auto_https off
}
https://localhost:@PORT@ {
    bind 127.0.0.1
    tls /bench/cert.pem /bench/key.pem
    root * /bench/public
    file_server
}
""".replace("@PORT@", str(ports["caddy"]))
    )
    (work / "nginx.conf").write_text(
        """worker_processes 1;
events { worker_connections 512; }
http {
    access_log off;
    keepalive_requests 100000;
    server {
        listen 127.0.0.1:@PORT@ ssl;
        listen 127.0.0.1:@PORT@ quic;
        http2 on;
        ssl_protocols TLSv1.3;
        ssl_conf_command Ciphersuites TLS_AES_128_GCM_SHA256;
        ssl_certificate /bench/cert.pem;
        ssl_certificate_key /bench/key.pem;
        root /bench/public;
    }
}
""".replace("@PORT@", str(ports["nginx"]))
    )
    # nginx's worker drops privileges. Only the public response fixture needs directory traversal.
    work.chmod(0o711)
    pids["caddy"] = container(
        stack, work, a.cpu, a.caddy, "caddy", ["run", "--config", "/bench/Caddyfile"]
    )
    pids["nginx"] = container(
        stack,
        work,
        a.cpu,
        a.nginx,
        "nginx",
        ["-c", "/bench/nginx.conf", "-g", "daemon off;"],
    )
    profiles = [
        (n, p, m, False)
        for n in names
        for p in ("h2", "h3")
        if (n, p) != ("node", "h3")
        for m in ("fast", "mixed")
    ]
    profiles += [("king", p, "fast", True) for p in ("h2", "h3")]
    profiles += [
        ("king", p, "handshake", h) for p in ("h2", "h3") for h in (False, True)
    ]
    if a.wait:
        profiles = [
            (n, p, "wait", False)
            for n in ("king", "king4", "go", "node")
            for p in ("h2", "h3")
            if (n, p) != ("node", "h3")
        ]

    def sample(n, p, m, h, check=False):
        cmd = [
            "taskset",
            "-c",
            a.clients,
            a.bin,
            "-port",
            ports[n],
            "-cert",
            cert,
            "-proto",
            p,
            "-mode",
            m,
            "-c",
            a.concurrency,
            "-n",
            1 if check else (a.mixed if m in ("mixed", "wait") else a.fast),
            "-rate",
            a.rate,
        ]
        if h:
            cmd.append("-hybrid")
        ticks0, _ = usage(pids[n])
        result = json.loads(
            invoke(cmd, env=dict(env, GOMAXPROCS="4"), text=True, timeout=30)
        )
        ticks1, rss = usage(pids[n])
        return dict(
            server=n,
            proto=p,
            profile=m,
            hybrid=h,
            cpu_seconds=ticks1 - ticks0,
            rss_mib=rss,
            **result,
        )

    for n, p, m, h in profiles:
        if m in ("fast", "wait"):
            r = sample(n, p, m, h, True)
            if r["OK"] != 1:
                raise RuntimeError(r)
    if a.browser:
        for _ in range(a.browser_checks):
            browser(work, a.browser, ports["king"])
    rng = random.Random(20261204)
    with a.output.open("x") as raw:
        writer = None
        for i in range(1, a.rounds + 1):
            order = profiles.copy()
            rng.shuffle(order)
            for args in order:
                row = dict(round=i, **sample(*args))
                if writer is None:
                    writer = csv.DictWriter(raw, fieldnames=row)
                    writer.writeheader()
                writer.writerow(row)
                raw.flush()
            if i == 1 or i % 10 == 0:
                print("Round", i, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--cpu", required=True, type=int)
    parser.add_argument(
        "--clients", required=True, help="client CPUs on other physical cores"
    )
    parser.add_argument("--rounds", type=int, default=100)
    parser.add_argument("--concurrency", type=int, default=8)
    parser.add_argument("--fast", type=int, default=2048)
    parser.add_argument("--mixed", type=int, default=100)
    parser.add_argument("--rate", type=int, default=500)
    parser.add_argument(
        "--wait", action="store_true", help="application handlers with 5% 10ms waits"
    )
    parser.add_argument("--browser")
    parser.add_argument("--browser-checks", type=int, default=1)
    parser.add_argument("--php", default="php")
    parser.add_argument("--caddy", default="caddy:2-alpine")
    parser.add_argument("--nginx", default="nginx:1.29-alpine")
    args = parser.parse_args()
    args.bin = args.bin.resolve()
    with (
        tempfile.TemporaryDirectory(prefix="king-server-bench-") as tmp,
        ExitStack() as stack,
    ):
        try:
            run(args, Path(tmp), stack)
        except BaseException:
            for log in Path(tmp).glob("*.log"):
                print(log.name, log.read_text()[-1500:])
            raise
