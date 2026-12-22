# HTTP/3 server: baseline and architecture decision

The feature branch implements the persistent listener lifecycle and per-connection scheduling of completed request streams. The worker mode runs synchronous PHP handlers outside the network loop. The supervisor enforces queue and execution deadlines and replaces failed workers within the configured restart budget. The CLI service starts native HTTP/3 by default and owns the optional HTTPS listener on TCP in the same process.

## Verified baseline

* `king_http3_server_listen()` in `extension/src/server/http3/local_listener_leaf.inc` invokes a handler with a locally constructed request. It is not a network listener. The common `king_server_listen()` dispatcher selects this local surface, not a persistent network server.
* `king_http3_server_listen_once()` creates an LSQUIC engine and UDP socket, processes one request and returns after sending its response. The runtime has a single connection, stream, request and response slot. `on_new_stream` rejects another active stream. Its teardown closes that runtime. See `http3/lsquic_listen_once.inc` and `http3/lsquic_stream_runtime.inc`.
* The existing handler invocation calls PHP synchronously through `zend_call_function` in `server/local_listener.inc`. A blocking handler would block a network loop if invoked in it.
* Cluster settings such as `cluster_workers` exist in the configuration, and the new HTTP/3 worker pool reads the system worker count at startup. The orchestrator's file worker executes pipeline jobs, not HTTP handlers. The HTTP/3 pool has a separate lifecycle tied to the listener.
* `docs/async-awaitables.md` describes HTTP/3 async wrappers as deferred synchronous runners; they cannot supply a nonblocking HTTP/3 server event loop. PHP session capabilities are process/thread bound (`server/session.c`) and cannot be passed to another process as raw resources.
* Existing HTTP/3 PHPTs exercise the local surface, one real on-wire request and single-request lifecycle. Four selected tests passed against the pinned LSQUIC build during this audit. They do not prove persistent connections, concurrent streams, browser interoperability or load behaviour.

## Decision

Keep the existing local and one-shot APIs and their behaviour intact. Add a separate, explicitly documented persistent server API and lifecycle; do not silently make `king_http3_server_listen()` or `king_server_listen()` change semantics. QUIC runs on a long-lived UDP socket and LSQUIC engine. Connection state belongs to each QUIC connection and request/response state belongs to each stream. Callbacks enqueue work and must not execute a blocking PHP handler in the network event loop.

Use a bounded pool of independently initialized PHP worker processes for ordinary synchronous handlers. The event-loop process dispatches bounded, serialized request messages and receives bounded response messages over local IPC. Workers load an application bootstrap locally; PHP closures, Zend objects, socket handles and `King\Session` resources are not serialized or shared across processes. Worker count, queue capacity, request/response size, deadlines and worker failure handling must have explicit limits. Worker process startup, crash recovery and shutdown must be implemented and tested; the existing cluster configuration alone does not provide them.

The new persistent API must specify its own request/session contract. Existing live session resources, cancellation callbacks, per-stream TLS reload and similar one-shot operations cannot simply be forwarded to another process. Where useful, add an explicitly scoped IPC control mechanism whose ownership, authorization, error and cancellation semantics are tested. Unsupported controls must fail explicitly. Do not claim compatibility with the legacy session contract until it is implemented and verified.

One network-loop process owning the UDP socket avoids assuming that generic `SO_REUSEPORT` provides correct QUIC connection-ID routing after rebinding or migration. Scaling beyond one network loop requires a separately verified connection-ID routing design, including migration and worker restarts. A single worker still serializes its PHP handlers; process isolation keeps a slow handler from blocking network I/O but does not make the worker parallel. Multi-worker scheduling and admission limits must be tested rather than inferred.

HTTP/3 and optional HTTP/2/HTTP/1.1 TCP listeners must share a coherent service lifecycle and configuration without pretending that one UDP listener serves TCP. The CLI service now configures the optional TCP protocols and Alt-Svc. The native TLS policy has independent wire coverage. Isolated Chromium loads pass over all three protocols on Linux. Actual TLS negotiation and certificate authentication must be reported separately.

## Acceptance conditions for subsequent implementation

* The network loop remains responsive while a handler blocks, times out or crashes.
* Separate clients and multiple streams on one connection do not share request state; their responses cannot be swapped.
* Queue saturation, oversized inputs, client disconnects and worker failure have bounded, deterministic behaviour.
* Startup, readiness, stop, drain, worker termination and cleanup are observable and testable without leaking processes or sockets.
* Existing local and one-shot API tests continue to pass; a real persistent server is tested with independent clients and browser traffic before being called production-ready.

## Implementation checklist

- [x] 1. Audit the existing server and decide ownership of sockets, connections, streams and workers.
- [x] 2. Open, poll and close a persistent HTTP/3 listener and verify immediate port reuse.
- [x] 3. Isolate overlapping streams and connections. Schedule complete requests round-robin across ready connections and FIFO within each connection. Check header/body isolation, an unfinished upload, a reset and connection teardown with an independent HTTP/3 peer.
- [x] 4. Dispatch blocking PHP handlers to separately initialized workers. Exercise mixed fast, sleeping and CPU-bound handlers. The event loop must continue servicing packets and QUIC timers when a worker is busy.
- [x] 5. Bound admission, queues and deadlines. Test worker death including shared-lock owner death, fair progress under overload, recovery and cancellation without indefinite waits.
- [x] 6. Configure HTTP/3, HTTP/2 and HTTP/1.1 consistently. The service defaults to native HTTP/3. Each TLS/TCP fallback is independently selectable via the existing King configuration.
- [x] 7. Enforce server TLS/PQC policy and verify negotiated groups, fail-closed behaviour, resumption and early-data handling on native HTTP/3, HTTP/2 and HTTP/1.1. See [policy and scope](pqc.md#native-web-server-policy).
- [x] 8. Add operational telemetry and cross-node upload notifications. Measure queue delays and event-loop lag. Publish bucket-scoped events after a successful durable write. Test upload on A and an authorized WebSocket on B, tenant isolation, duplicate handling, reconnects and broker backpressure without blocking the network loop.
- [x] 9. Verify function, isolation, interoperability and failure handling end to end. The Linux native suite, PostgreSQL two-node exercise and fresh Chromium profiles passed.
- [x] 10. Compare throughput and p99 latency against Node.js and Go on one pinned core. Use the same supported wire protocol, TLS configuration, responses, concurrency and offered load. Run each configuration 100 times, randomize order and report dispersion, CPU, RSS, errors and timeouts. Separate QUIC-handshake benchmarks from steady-state scheduling. A performance win requires higher sustained successful throughput at a common latency/error budget against both baselines and lower p99 under matched mixed load. See the [measured comparison](server-performance.md). Results depend on protocol and workload.

The interoperability test is `extension/tests/807-http3-persistent-multiplex.phpt`. Set `KING_TEST_AIOQUIC_PYTHON` to an interpreter containing aioquic 1.3.0 and set `KING_LSQUIC_LIBRARY` to the built LSQUIC library. The test verifies a locally issued certificate for localhost. The peer holds one upload open on each of two connections, checks the other responses, cancels one stream, closes that connection and then finishes the surviving upload.


The worker-pool test is `extension/tests/808-http3-worker-pool.phpt`. It uses the same independent peer and deliberately gates completion of sleeping and CPU-bound PHP handlers. A fresh handshake, QUIC PING and binary echo must finish before the gate opens. With both workers occupied the peer checks QUIC progress and cancels one stream. The late result must be discarded and the next request must receive its own response. The test also covers failed bootstrap rollback, handler exceptions, process exit, degraded operation and reaping on listener shutdown.


The overload and recovery test is `extension/tests/809-http3-worker-recovery.phpt`. Five independent QUIC connections share one PHP worker. The peer checks both admission limits, queue expiry, cancellation and round-robin service after releasing a blocked handler. It checks worker identity and handler invocations across process exits, restart-budget exhaustion, a real 30-second execution timeout and a replacement stuck in bootstrap. `extension/tests/810-ticket-ring-owner-death.phpt` compiles the native ticket-ring implementation and exercises bounded contention, owner death, new ticket writes, independent and inherited attachments, and last-detach cleanup on Linux.

The protocol matrix in `extension/tests/811-server-protocol-fallback.phpt` runs the CLI service with all four combinations of TCP flags on IPv4 loopback. It uses aioquic, hyper-h2, an HTTP/2-enabled curl, Python TLS and an isolated certificate. It checks negotiated protocols, application-visible protocol, shared worker identity, untrusted certificates, HTTP/1.1 pipelining, HTTP/2 multiplexing and cancellation, socket conflicts and service shutdown. On Linux it also checks process ownership and abrupt supervisor death. Install h2 4.3.0 alongside aioquic in the test interpreter. The companion test `812-server-protocol-config.phpt` covers native config defaults, aliases, serialization and invalid values. See [running the server](http3.md#running-the-server) for build requirements and current protocol limits.

The [TCP listener tests](../extension/tests/820-server-tcp-vhosts.phpt) exercise three TLS names, HTTP authority checks, successful and rejected certificate reloads, file-backed uploads, partial responses, socket streams and a WebSocket relay. The network process owns client TLS. A worker passes a response descriptor over its Unix socket. The listener polls that descriptor as the client becomes writable and releases it on completion or cancellation. See the [TCP worker contract](http3.md#tcp-workers).

The [cross-node journal and subscription contract](../userland/bucket-watch/README.md) covers durability, authorization, retries and the dedicated WebSocket worker boundary. [Server metrics](telemetry.md#native-web-server-metrics) are verified against an independent TLS peer and with the network process intentionally delayed.
