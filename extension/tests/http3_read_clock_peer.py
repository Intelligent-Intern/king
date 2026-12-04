"""Check an upload's simulated expiry and reuse the same local QUIC connection."""
import asyncio
import sys
from pathlib import Path

from aioquic.asyncio import connect
from aioquic.h3.connection import H3_ALPN
from aioquic.quic.configuration import QuicConfiguration
from aioquic.quic.events import StreamReset, StopSendingReceived, StreamDataReceived

from http3_multiplex_peer import Peer


class ClockPeer(Peer):
    held = None

    def quic_event_received(self, event):
        if self.held is not None and getattr(event, "stream_id", None) == self.held:
            if isinstance(event, (StreamReset, StopSendingReceived)) or (
                isinstance(event, StreamDataReceived) and event.end_stream
            ):
                self.expired.set()
        super().quic_event_received(event)


async def exercise(port, cert, clock):
    config = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN, server_name="localhost")
    config.load_verify_locations(cert)
    async with connect("127.0.0.1", port, configuration=config, create_protocol=ClockPeer) as peer:
        peer.expired = asyncio.Event()
        peer.held = peer.begin(b"upload", b"first part", finish=False)
        await peer.verify(peer.begin(b"before", b"ok"), b"before", b"ok")
        Path(clock).touch()
        await asyncio.wait_for(peer.expired.wait(), 3)
        await peer.verify(peer.begin(b"after", b"ok"), b"after", b"ok")


if __name__ == "__main__":
    asyncio.run(asyncio.wait_for(exercise(int(sys.argv[1]), *sys.argv[2:]), 10))
