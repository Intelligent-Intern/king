"""Verifies behavior using gates rather than comparing wall-clock races."""
import asyncio
import sys
from pathlib import Path

from aioquic.asyncio import connect
from aioquic.h3.connection import H3_ALPN
from aioquic.quic.configuration import QuicConfiguration
from http3_multiplex_peer import Peer


async def entered(directory, name):
    marker = directory / (name + ".entered")
    while not marker.exists() or not marker.read_text():
        await asyncio.sleep(0.005)
    return int(marker.read_text())


async def answer(peer, name, data=b"", status=b"201"):
    stream = peer.begin(name, data)
    reply = peer.replies[stream]
    await reply.finished
    assert reply.headers[b":status"] == status
    if status == b"201":
        assert reply.headers[b"x-marker"] == name and reply.body == data
        return int(reply.headers[b"x-pid"])
    assert not reply.body


async def exercise(port, cert, directory):
    config = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN, server_name="localhost")
    config.load_verify_locations(cert)
    async with connect("127.0.0.1", port, configuration=config, create_protocol=Peer) as peer:
        for name in ("sleep", "cpu"):
            slow = peer.begin(name.encode(), b"slow")
            busy_pid = await entered(directory, name)
            await peer.ping()
            # Complete a fresh TLS/QUIC handshake while the handler is still busy.
            async with connect("127.0.0.1", port, configuration=config, create_protocol=Peer) as other:
                assert await answer(other, b"quick") != busy_pid
            assert await answer(peer, b"binary", bytes(range(256)) * 1536) != busy_pid
            assert not peer.replies[slow].finished.done()
            (directory / (name + ".release")).touch()
            await peer.replies[slow].finished
            assert peer.replies[slow].body == b"slow"

        cancelled = peer.begin(b"cancel", b"stale response")
        await entered(directory, "cancel")
        occupied = peer.begin(b"occupied", b"other job")
        await entered(directory, "occupied")
        peer._quic.stop_stream(cancelled, 0x10c)
        peer.transmit()
        queued = peer.begin(b"queued", b"new response")
        await peer.ping()
        assert not peer.replies[queued].finished.done()
        (directory / "cancel.release").touch()
        await peer.replies[queued].finished
        assert peer.replies[queued].headers[b"x-marker"] == b"queued"
        assert peer.replies[queued].body == b"new response"
        assert not peer.replies[occupied].finished.done()
        (directory / "occupied.release").touch()
        await peer.replies[occupied].finished

        await answer(peer, b"throw", status=b"500")
        await answer(peer, b"exit", status=b"502")
        await answer(peer, b"survivor", b"ok")
        peer.begin(b"stop", b"block until shutdown")
        await entered(directory, "stop")
        await peer.ping()


if __name__ == "__main__":
    asyncio.run(asyncio.wait_for(exercise(int(sys.argv[1]), sys.argv[2], Path(sys.argv[3])), 15))
