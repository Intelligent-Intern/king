import concurrent.futures
import json
import os
import subprocess as sp
import time
from pathlib import Path
from urllib.request import urlopen

root = "/api/v1/chirps"
bodies = {}
for path in [root, root + "?page=2", root + "?page=1"] + [
    root + "/" + str(i) for i in range(101, 201)
]:
    with urlopen("http://127.0.0.1:41832" + path, timeout=3) as resp:
        assert resp.status == 200
        bodies[path] = (
            resp.read().decode().replace("127.0.0.1:41832/api/", "127.0.0.1:41834/api/")
        )
paths = []
detail = 0
for i in range(5000):
    ix = i % 10
    if ix < 5:
        path = root
    elif ix < 7:
        path = root + "?page=2"
    elif ix == 7:
        path = root + "?page=1"
    else:
        pool = 100 if detail % 5 == 4 else 20
        path = root + "/" + str(200 - (detail // 5) % pool)
        detail += 1
    paths.append(path)
Path("workload.json").write_text(json.dumps({"Paths": paths, "Bodies": bodies}))
rows = []


def client(proto, count):
    cmd = [
        "taskset",
        "-c",
        "2,4,6,12",
        "./client",
        "-mode",
        "fast",
        "-proto",
        proto,
        "-port",
        "41834",
        "-cert",
        "cert.pem",
        "-workload",
        "workload.json",
        "-c",
        "8",
        "-n",
        str(count),
    ]
    return json.loads(
        sp.check_output(
            cmd,
            env=dict(os.environ, GOMAXPROCS="2"),
            stderr=sp.STDOUT if proto == "h2" else None,
            text=True,
        )
    )


for i in range(4):
    for proto in ("h2", "h3") if i % 2 == 0 else ("h3", "h2"):
        count = 500 if i == 0 else 20000
        start = time.monotonic()
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
            futures = [executor.submit(client, proto, count) for _ in range(4)]
            results = [future.result() for future in futures]
        elapsed = time.monotonic() - start
        row = {
            "proto": proto,
            "round": i,
            "seconds": elapsed,
            "rps": sum(r["OK"] for r in results) / elapsed,
            "clients": results,
        }
        assert all(
            r["OK"] == count and not r["Errors"] and not r["Timeouts"] for r in results
        ), row
        if i:
            rows.append(row)
        Path("native-results.json").write_text(json.dumps(rows, indent=2))
        print("native", i, proto, round(row["rps"]), flush=True)

sustained = []
for i in range(3):
    cmd = [
        "taskset",
        "-c",
        "2,4,6,12",
        "./client",
        "-mode",
        "fast",
        "-proto",
        "h3",
        "-port",
        "41834",
        "-cert",
        "cert.pem",
        "-c",
        "8",
        "-n",
        "750000",
    ]
    row = json.loads(
        sp.check_output(cmd, env=dict(os.environ, GOMAXPROCS="4"), text=True)
    )
    assert row["OK"] == 750000 and row["Errors"] == row["Timeouts"] == 0, row
    sustained.append(row)
    Path("sustained.json").write_text(json.dumps(sustained, indent=2))
    print("sustained", i + 1, round(row["Rate"]), row["Seconds"], flush=True)
