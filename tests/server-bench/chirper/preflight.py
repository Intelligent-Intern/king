from pathlib import Path

import requests

ports = [41831, 41832]
root = "/api/v1/chirps"
paths = [root, root + "?page=2", root + "?page=1"] + [
    root + "/" + str(i) for i in range(101, 201)
]
bodies = {p: [] for p in ports}
for path in paths:
    pair = []
    for p in ports:
        r = requests.get(
            f"http://127.0.0.1:{p}" + path,
            headers={"Accept-Encoding": "identity"},
            timeout=3,
        )
        r.raise_for_status()
        assert "application/json" in r.headers["Content-Type"]
        if "?" in path or path == root:
            rows = r.json()["data"]
            start = 150 if "page=2" in path else 200
            assert [v["id"] for v in rows] == list(range(start, start - 50, -1)), (
                p,
                path,
            )
        else:
            assert r.json()["id"] == int(path.rsplit("/", 1)[1])
        bodies[p].append(r.text)
        pair.append(r.text.replace(str(p) + "/api/", "PORT/api/"))
    assert pair[0] == pair[1], path
for p, values in bodies.items():
    Path(f"valid-{p}.lua").write_text(
        "return {\n"
        + "".join(
            "  [ [==[" + body + "]==] ] = true,\n" for body in sorted(set(values))
        )
        + "}\n"
    )
print(f"{len(paths)} routes matched including all fields and pagination links")
