"""Loopback HTTP/3 interoperability peer. Test dependency: aioquic 1.3.0."""
import asyncio
import sys
from contextlib import AsyncExitStack
from dataclasses import dataclass, field

from aioquic.asyncio import QuicConnectionProtocol, connect
from aioquic.h3.connection import H3_ALPN, H3Connection
from aioquic.h3.events import DataReceived, HeadersReceived
from aioquic.quic.configuration import QuicConfiguration
from aioquic.quic.events import ConnectionTerminated


@dataclass
class Reply:
    finished: asyncio.Future
    headers: dict = field(default_factory=dict)
    body: bytearray = field(default_factory=bytearray)


class Peer(QuicConnectionProtocol):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.http = H3Connection(self._quic)
        self.replies = {}

    def begin(self, name, body, finish=True):
        stream = self._quic.get_next_available_stream_id()
        self.replies[stream] = Reply(asyncio.get_running_loop().create_future())
        self.http.send_headers(stream, [
            (b":method", b"POST"), (b":scheme", b"https"), (b":authority", b"localhost"),
            (b":path", b"/" + name), (b"x-marker", name),
        ])
        self.http.send_data(stream, body, end_stream=finish)
        self.transmit()
        return stream

    def quic_event_received(self, event):
        if isinstance(event, ConnectionTerminated) and event.error_code:
            print(f"QUIC close {event.error_code:#x}: {event.reason_phrase}", file=sys.stderr)
        for part in self.http.handle_event(event):
            if not isinstance(part, (HeadersReceived, DataReceived)):
                continue
            reply = self.replies[part.stream_id]
            if isinstance(part, HeadersReceived):
                reply.headers.update(part.headers)
            else:
                reply.body.extend(part.data)
            if part.stream_ended and not reply.finished.done():
                reply.finished.set_result(None)

    async def verify(self, stream, name, body):
        reply = self.replies[stream]
        await reply.finished
        assert reply.headers[b":status"] == b"201"
        assert reply.headers[b"x-marker"] == name
        counter, payload = reply.body.split(b" ", 1)
        assert counter.isdigit() and payload == b"/" + name + b" " + body


async def exercise(port, certificate):
    config = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN, server_name="localhost")
    config.load_verify_locations(certificate)
    async with AsyncExitStack() as stack:
        async def open_peer():
            return await stack.enter_async_context(connect(
                "127.0.0.1", port, configuration=config, create_protocol=Peer))

        first, second = await open_peer(), await open_peer()
        held = first.begin(b"held", b"first ", finish=False)
        abandoned = second.begin(b"abandoned", b"second ", finish=False)
        assert held == abandoned  # Stream IDs repeat on independent connections.
        pending = []
        for i in range(32):
            for prefix, peer in [(b"A", first), (b"B", second)]:
                name = prefix + str(i).encode()
                body = name * 640
                stream = peer.begin(name, body)
                pending.append(peer.verify(stream, name, body))
        await asyncio.gather(*pending)
        assert not first.replies[held].finished.done()
        assert not second.replies[abandoned].finished.done()
        second._quic.reset_stream(abandoned, 0x10c)  # H3_REQUEST_CANCELLED
        second.transmit()
        stream = second.begin(b"after-reset", b"ok")
        await second.verify(stream, b"after-reset", b"ok")
        second.close()
        await second.wait_closed()
        first.http.send_data(held, b"last", end_stream=True)
        first.transmit()
        await first.verify(held, b"held", b"first last")
        # Cycle through twice the advertised 64 concurrent streams on one connection.
        for batch in range(16):
            replies = []
            for slot in range(8):
                name = f"reuse-{batch}-{slot}".encode()
                replies.append(first.verify(first.begin(name, name), name, name))
            await asyncio.gather(*replies)


if __name__ == "__main__":
    asyncio.run(asyncio.wait_for(exercise(int(sys.argv[1]), sys.argv[2]), 12))
