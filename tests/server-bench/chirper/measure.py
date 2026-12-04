import json
import os
import subprocess
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
os.chdir(HERE)
hz = os.sysconf("SC_CLK_TCK")
matrix = [
    ("king", "/up", "close"),
    ("rust", "/up", "close"),
    ("king", "/json", "close"),
    ("king", "/api/v1/chirps", "close"),
    ("rust", "/api/v1/chirps", "close"),
    ("rust", "/api/v1/chirps", "keep-alive"),
]


def ticks(pid):
    fields = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])


def measure(case, connections, seconds, extra_pids=()):
    server, path, policy = case
    port = 41831 if server == "king" else 41832
    pid = int(Path(f"{server}.pid").read_text())
    pids = [pid, *extra_pids]
    for worker in pids:
        for thread in Path(f"/proc/{worker}/task").iterdir():
            assert os.sched_getaffinity(int(thread.name)) == {8}
    args = [
        "taskset",
        "-c",
        "2,4,6,12",
        "tools/usr/bin/wrk",
        "-t" + str(min(4, connections)),
        "-c" + str(connections),
        "-d" + str(seconds) + "s",
        "-s",
        "stats.lua",
        "-H",
        "Connection: " + policy,
        "-H",
        "Accept-Encoding: identity",
        f"http://127.0.0.1:{port}" + path,
    ]
    start = time.monotonic()
    cpu = sum(ticks(p) for p in pids)
    out = subprocess.check_output(args, text=True)
    pct = (sum(ticks(p) for p in pids) - cpu) / hz / (time.monotonic() - start) * 100
    numbers = list(
        map(
            int,
            next(l for l in out.splitlines() if l.startswith("METRIC ")).split()[1:],
        )
    )
    duration, total, good, bad, p50, p95, p99, *socket_errors = numbers
    assert good and total == good + bad, (case, out)
    result = {
        "server": server,
        "path": path,
        "connection": policy,
        "concurrency": connections,
        "duration_s": duration / 1e6,
        "workers": len(pids),
        "valid": good,
        "invalid": bad,
        "connect_read_write_timeout": socket_errors,
        "rps": good * 1e6 / duration,
        "p50_ms": p50 / 1000,
        "p95_ms": p95 / 1000,
        "p99_ms": p99 / 1000,
        "server_cpu_pct": pct,
    }
    return result


if __name__ == "__main__":
    for case in matrix:
        warm = measure(case, 32, 2)
        assert warm["invalid"] == 0, (case, warm)
    runs = []

    def save(row):
        runs.append(row)
        Path("results.json").write_text(json.dumps(runs, indent=2) + "\n")
        print(
            row["server"],
            row["path"],
            row["connection"],
            row["concurrency"],
            round(row["rps"]),
            row["invalid"],
            row["connect_read_write_timeout"],
            flush=True,
        )

    for rep in range(3):
        for case in matrix if rep % 2 == 0 else matrix[::-1]:
            save(dict(measure(case, 32, 12), repeat=rep + 1))
    for connections in (1, 8, 128):
        save(dict(measure(("king", "/json", "close"), connections, 8), repeat="sweep"))
