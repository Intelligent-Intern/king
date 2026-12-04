"""Cross-process delivery over King TLS, PostgreSQL and an independent WebSocket client."""
import asyncio
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack, contextmanager
import hashlib
import http.client
import json
import os
from pathlib import Path
import secrets
import select
import signal
import socket
import ssl
import subprocess
import sys
import time
import uuid

from aioquic.asyncio import connect as quic_connect
from aioquic.h3.connection import H3_ALPN
from aioquic.quic.configuration import QuicConfiguration
from websockets.sync.client import connect as ws_connect
from websockets.exceptions import InvalidStatus

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "extension/tests"))
from http3_multiplex_peer import Peer

work = Path(sys.argv[1])
env = dict(os.environ, KING_TEST_ALPHA=secrets.token_hex(24), KING_TEST_BETA=secrets.token_hex(24))
env["KING_SERVER_METRICS_SOCKET"] = str(work / "telemetry.sock")
php = os.environ.get("TEST_PHP_EXECUTABLE", "php")
trust = ssl.create_default_context(cafile=str(work / "cert.pem"))


def port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def sql(query):
    return subprocess.check_output(["psql", "-XAtqc", query], text=True, timeout=3).strip()


@contextmanager
def process(args, extra_env=None):
    with (work / "nodes.log").open("a+") as log:
        proc = subprocess.Popen([php, *args], env=env | (extra_env or {}), stdout=subprocess.PIPE, stderr=log, start_new_session=True)
        try:
            assert select.select([proc.stdout], [], [], 6)[0], "node readiness timed out"
            ready = proc.stdout.readline()
            assert ready == b"READY\n", (args, ready, proc.poll(), proc.stdout.readline() if ready == b"\n" else "")
            yield proc
        except BaseException:
            log.seek(0)
            print(log.read()[-2500:], file=sys.stderr)
            raise
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(3)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()


def upload(a, operation, data=b"payload", tenant="ALPHA", bucket="inbox"):
    conn = http.client.HTTPSConnection("localhost", a, timeout=4, context=trust)
    try:
        conn.request("POST", f"/upload?bucket={bucket}&object=invoice.pdf", data, headers={
            "authorization": "Bearer " + env["KING_TEST_" + tenant], "idempotency-key": operation})
        response = conn.getresponse()
        return response.status, response.read()
    finally:
        conn.close()


@contextmanager
def watch(after=None, token=None, bucket="inbox"):
    b = port()
    with process([str(ROOT / "tests/realtime/bucket-watch-node.php"), str(b)], {"PGAPPNAME": "king-watch-fixture"}):
        url = f"ws://127.0.0.1:{b}/watch?bucket={bucket}"
        if after is not None:
            url += "&after=" + after
        deadline = time.monotonic() + 2
        while True:
            try:
                ws = ws_connect(url, additional_headers={"authorization": "Bearer " + (token or env["KING_TEST_ALPHA"])},
                                open_timeout=2, close_timeout=.1, proxy=None)
                break
            except ConnectionRefusedError:
                if time.monotonic() >= deadline:
                    raise
        with ws:
            ack = json.loads(ws.recv(timeout=2))
            assert ack == {"event": "subscribed", "bucket": bucket, "cursor": after or "0"}, ack
            yield ws


def snapshot(node):
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as receiver:
        receiver.bind(env["KING_SERVER_METRICS_SOCKET"])
        try:
            receiver.settimeout(3)
            node.send_signal(signal.SIGUSR1)
            return json.loads(receiver.recv(65536))
        finally:
            os.unlink(env["KING_SERVER_METRICS_SOCKET"])


async def backpressure(a, node):
    config = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN, server_name="localhost")
    config.load_verify_locations(str(work / "cert.pem"))
    async with quic_connect("127.0.0.1", a, configuration=config, create_protocol=Peer) as quic:
        with subprocess.Popen(["psql", "-XAtq"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as locker:
            try:
                locker.stdin.write("BEGIN; LOCK king_bucket_heads IN ACCESS EXCLUSIVE MODE; SELECT 'held';\n")
                locker.stdin.flush()
                assert locker.stdout.readline().strip() == "held"
                pending = [asyncio.create_task(asyncio.to_thread(upload, a, str(uuid.uuid4()))) for _ in range(2)]
                deadline = time.monotonic() + 2
                while int(await asyncio.to_thread(sql, "SELECT count(*) FROM pg_stat_activity WHERE wait_event_type='Lock' AND query LIKE 'INSERT INTO king_bucket_heads%'")) < 2:
                    assert time.monotonic() < deadline and not any(job.done() for job in pending), "upload did not wait for broker"
                    await asyncio.sleep(.005)
                # Queue a third request while both workers are waiting for locks.
                queued = asyncio.create_task(asyncio.to_thread(upload, a, str(uuid.uuid4()), bucket="private"))
                await asyncio.wait_for(quic.ping(), .4)
                assert not any(job.done() for job in pending), "QUIC ping had to wait for blocked upload worker"
                assert all(reply[0] == 503 for reply in await asyncio.gather(*pending))
                assert (await queued)[0] == 403
                readings = snapshot(node)
                assert readings["king.server.queue_wait_ms"] >= 100, readings
            finally:
                locker.stdin.close()


def exercise():
    a = port()
    with process([str(ROOT / "bin/king-webserver"), "127.0.0.1", str(a), "localhost",
                  str(ROOT / "tests/realtime/bucket-handler.php")]) as node:
        operation = str(uuid.uuid4())
        try:
            with watch(token="unauthorized"):
                raise AssertionError("unauthorized WebSocket upgraded")
        except InvalidStatus as e:
            assert e.response.status_code == 403
        with watch() as ws:
            for tenant, bucket in [("BETA", "inbox"), ("ALPHA", "archive")]:
                assert upload(a, str(uuid.uuid4()), tenant=tenant, bucket=bucket)[0] == 200
            assert upload(a, str(uuid.uuid4()), bucket="private")[0] == 403
            assert upload(a, str(uuid.uuid4()), data=b"x"*5000)[0] == 503
            # Force an actual sidecar rename failure after payload creation.
            broken_id = str(uuid.uuid4())
            scope = hashlib.sha256(b'["alpha","inbox"]').hexdigest()
            digest = hashlib.sha256(b"payload").hexdigest()
            broken_key = hashlib.sha256((scope + broken_id + digest).encode()).hexdigest()
            (Path(env["KING_TEST_STORE"]) / (broken_key + ".meta")).mkdir()
            assert upload(a, broken_id)[0] == 503
            assert sql("SELECT count(*) FROM king_bucket_events") == "2"
            # Repeated operation IDs, including simultaneous requests, deliver one event.
            with ThreadPoolExecutor(max_workers=2) as pool:
                replies = list(pool.map(lambda _: upload(a, operation), range(2)))
            assert replies[0] == replies[1] and replies[0][0] == 200, replies
            receipt = json.loads(replies[0][1])
            event = json.loads(ws.recv(timeout=3))
            assert event == {"event": "object.available", "bucket": "inbox", "cursor": "1",
                             "event_id": operation, "object_id": "invoice.pdf", "size": 7,
                             "storage_key": receipt["storage_key"]}, event
            assert (Path(env["KING_TEST_STORE"]) / receipt["storage_key"]).read_bytes() == b"payload"
            assert upload(a, operation, b"changed")[0] == 409
            try:
                raise AssertionError(("unexpected event", ws.recv(timeout=.15)))
            except TimeoutError:
                pass
        missed = str(uuid.uuid4())
        assert upload(a, missed)[0] == 200
        with watch(after="1") as resumed:
            replay = json.loads(resumed.recv(timeout=3))
            assert replay["cursor"] == "2" and replay["event_id"] == missed
            asyncio.run(backpressure(a, node))
            next_id = str(uuid.uuid4())
            assert upload(a, next_id)[0] == 200
            recovered = json.loads(resumed.recv(timeout=3))
            assert recovered["cursor"] == "3" and recovered["event_id"] == next_id
        assert sql("SELECT count(*) FROM king_bucket_events") == "5"


def replay_all_watchers():
    # Independent subscribers per tenant/bucket, each retaining its own cursor.
    scopes = [(tenant, bucket) for tenant in ("ALPHA", "BETA") for bucket in ("inbox", "archive")]
    count = int(os.environ.get("KING_TEST_WATCHERS", "8"))
    if count < 4 or count > 96 or count % len(scopes):
        raise ValueError("use a multiple of four between 4 and 96 for this disposable 100-slot cluster")
    subscribers = scopes * (count // len(scopes))
    cursors = []
    for tenant, bucket in subscribers:
        scope = hashlib.sha256(json.dumps([tenant.lower(), bucket], separators=(",", ":")).encode()).hexdigest()
        cursors.append(int(sql(f"SELECT COALESCE((SELECT seq FROM king_bucket_heads WHERE scope='{scope}'),0)")))

    def sessions():
        return int(sql("SELECT count(*) FROM pg_stat_activity WHERE application_name='king-watch-fixture'"))

    def open_all(stack):
        return [stack.enter_context(watch(str(cursor), env["KING_TEST_" + tenant], bucket))
                for (tenant, bucket), cursor in zip(subscribers, cursors)]

    def wave():
        operations = {}
        for tenant, bucket in scopes:
            operation = str(uuid.uuid4())
            assert upload(port_a, operation, tenant=tenant, bucket=bucket)[0] == 200
            operations[tenant, bucket] = operation
        return operations

    def check_all(peers, operations):
        for i, peer in enumerate(peers):
            tenant, bucket = subscribers[i]
            event = json.loads(peer.recv(timeout=3))
            assert (event["bucket"], event["cursor"], event["event_id"]) == (
                bucket, str(cursors[i] + 1), operations[tenant, bucket]), event
            cursors[i] += 1

    assert sessions() == 0
    port_a = port()
    with process([str(ROOT / "bin/king-webserver"), "127.0.0.1", str(port_a), "localhost",
                  str(ROOT / "tests/realtime/bucket-handler.php")]):
        with ExitStack() as stack:
            peers = open_all(stack)
            active = sessions()
            assert active == len(peers)
            check_all(peers, wave())
        assert sessions() == 0
        missed = [wave() for _ in range(3)]
        with ExitStack() as stack:
            peers = open_all(stack)
            assert sessions() == active
            for operations in missed:
                check_all(peers, operations)
            check_all(peers, wave())
    assert sessions() == 0
    print(json.dumps({"watchers":len(subscribers), "scopes":len(scopes), "pg_watch_sessions":active,
                      "sessions_after_disconnect":0, "max_connections":int(sql("SHOW max_connections")),
                      "replayed":len(subscribers)*len(missed), "verified_live":len(subscribers)*2}))


exercise()
replay_all_watchers()
print("OK: live delivery, isolation, replay, idempotency, durable-write failure and QUIC progress during broker backpressure")
