"""One real PHP worker, competing QUIC connections and independent scheduler deadlines."""
import asyncio
import sys
from contextlib import AsyncExitStack
from pathlib import Path

from aioquic.asyncio import connect
from aioquic.h3.connection import H3_ALPN
from aioquic.quic.configuration import QuicConfiguration
from http3_multiplex_peer import Peer
from http3_pool_peer import answer, entered


async def wait_for_workers(directory, count):
    while len((directory / 'pids').read_text().splitlines()) < count:
        await asyncio.sleep(.01)


async def ready_pid(peer):
    while True:
        reply = peer.replies[peer.begin(b"probe", b"")]
        await reply.finished
        if reply.headers[b":status"] == b"201":
            return int(reply.headers[b"x-pid"])
        assert reply.headers[b":status"] == b"503"
        await asyncio.sleep(.025)


async def exercise(port, cert, directory):
    config = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN, server_name="localhost")
    config.load_verify_locations(cert)
    async with AsyncExitStack() as stack:
        peers = [await stack.enter_async_context(connect(
            "127.0.0.1", port, configuration=config, create_protocol=Peer)) for _ in range(5)]
        first, second = peers[:2]
        slow = first.replies[first.begin(b"sleep", b"hold")]
        original = await entered(directory, "sleep")
        pending = []
        for peer in peers[:4]:
            for i in range(16):
                pending.append(peer.replies[peer.begin(f"never{i}".encode(), b"")])
            await peer.ping()
            if peer is first:
                await answer(first, b"never-local", status=b"503")
                assert not pending[0].finished.done()
        # The per-client and listener cap each reject while earlier work is still queued.
        await answer(peers[4], b"never-global", status=b"503")
        assert not any(reply.finished.done() for reply in pending)
        await asyncio.wait_for(asyncio.gather(*(reply.finished for reply in pending)), 3)
        assert all(reply.headers[b":status"] == b"503" for reply in pending)
        assert not slow.finished.done()
        # These three peers have completed their admission assertions. Close
        # them before the worker-deadline phase outlasts their idle timeout.
        for peer in peers[2:]:
            peer.close()
            await peer.wait_closed()
        # With one worker busy, queue a burst on A and a single request on B.
        abandoned = first.begin(b"never-cancelled", b"")
        first._quic.stop_stream(abandoned, 0x10c)
        first.transmit()
        burst = [first.replies[first.begin(f"fair-a{i}".encode(), b"")] for i in range(8)]
        await first.ping()
        other = second.replies[second.begin(b"fair-b", b"")]
        await second.ping()
        (directory / "sleep.release").touch()
        await asyncio.gather(slow.finished, other.finished, *(r.finished for r in burst))
        order = (directory / "handled").read_text().splitlines()
        assert len(order) == 9 and order.index("/fair-b") <= 1, order
        assert all(r.headers[b":status"] == b"201" for r in [other, *burst])
        await answer(first, b"exit", status=b"502")
        await wait_for_workers(directory, 2)
        replacement = await ready_pid(second)
        assert replacement != original
        await answer(first, b"exit", status=b"502")
        # Slot has used its one replacement in this window. QUIC still responds.
        await asyncio.sleep(.3)
        await first.ping()
        assert len((directory / 'pids').read_text().splitlines()) == 2
        await answer(second, b"during-cooldown", status=b"503")
        await asyncio.wait_for(wait_for_workers(directory, 3), 5)
        assert await ready_pid(second) != replacement
        assert (directory / "handled").read_text().splitlines().count("/exit") == 2

        job = first.replies[first.begin(b"deadline", b"")]
        timed_out = await entered(directory, "deadline")
        await answer(second, b"never-queued", status=b"503")
        await second.ping()
        (directory / "delay-bootstrap").touch()
        async with asyncio.timeout(35):
            while not job.finished.done():
                await asyncio.gather(first.ping(), second.ping())
                await asyncio.wait([job.finished], timeout=1)
        assert job.headers[b":status"] == b"504"
        await wait_for_workers(directory, 4)
        await asyncio.wait_for(first.ping(), 1)
        await asyncio.wait_for(answer(second, b"during-bootstrap", status=b"503"), 1)
        # A stuck replacement never becomes dispatchable. Supervise its 5 s
        # readiness deadline while continuing to serve the network.
        await asyncio.wait_for(wait_for_workers(directory, 5), 8)
        (directory / "allow-bootstrap").touch()
        assert await ready_pid(first) != timed_out
        assert not any(s.startswith("/never") for s in (directory / "handled").read_text().splitlines())


if __name__ == "__main__":
    asyncio.run(asyncio.wait_for(exercise(int(sys.argv[1]), sys.argv[2], Path(sys.argv[3])), 50))
