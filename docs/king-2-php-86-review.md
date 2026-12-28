# King 2.0 and PHP 8.6 — decision plan

Review baseline: King 1.3.1 (9e3167e8), PHP 8.6.1 source archive (SHA-256
`0f10e14e6ba8727db99623ec63f71db63f7057bb64553b6da5b6332673cb95dd`).
No public API removal has been approved. The target matrix proposed here is PHP 8.5 and 8.6, Linux x86-64 and ARM64. The previous release also shipped PHP 8.1. Confirm retiring 8.1 alongside 8.2–8.4 before finalizing the matrix.

## Decisions for review

| Area | PHP 8.6 | King 1.3.1 | Proposed decision |
| --- | --- | --- | --- |
| Waiting for multiple descriptors | `Io\Poll` and the C API in `main/php_poll.h` support persistent registration and platform backends including epoll and kqueue. | The HTTP/3 listener prepares a poll array on each tick for UDP, workers and TCP. It also handles deadlines and dispatch. | [Adaptive Linux polling](listener-polling.md) uses PHP 8.6 epoll for sparse sets and direct polling for dense sets and PHP 8.5. Public calls are unchanged. |
| Single-session polling and awaitables | Readiness events describe I/O handles. | `king_poll` drains UDP and updates session state. `king_awaitable_poll` drives a pending operation. | Keep both. A single descriptor may cost less with a direct poll. |
| TLS session reuse and early data | OpenSSL stream contexts support session callbacks, caching and TLS 1.3 early data. | King seeds LSQUIC with session material and exposes a ticket ring. The QUIC runtime owns transport state. | Keep the QUIC implementation. Compare only equivalent TCP stream paths. Treat resumption and early-data acceptance as separate observations. |
| Stream diagnostics | Stream errors and crypto status are available for PHP streams. | King exposes client, WebSocket and MCP diagnostics, including native protocol state. | Preserve protocol diagnostics. Consider attaching native stream details only where King receives a PHP stream. |
| TCP options | PHP stream contexts expose keepalive and socket buffer controls. | King sets SO_KEEPALIVE and TCP_NODELAY on owned descriptors and maintains a per-origin connection pool. | Keep native socket setup. Verify equivalent options for PHP-managed streams before sharing configuration. |
| Durations | Time\Duration is a typed interval. | Existing timeouts take integer milliseconds, including zero for nonblocking calls. | Retain integer semantics. Evaluate an optional adapter on 8.6 with explicit sub-millisecond rounding and overflow rules. |
| Binary encoding | pack/unpack add endian modifiers. | IIBIN includes schemas, framing and typed values. | Use PHP as an independent test oracle for primitive encodings. Keep the codec. |

## Evidence required before changing behavior

1. Trace the HTTP/3 data flag. In `extension/src/client/http3/lsquic_runtime.inc` the sent flag starts false. `request_response.inc` returns the flag. Test 503 expects true in some resumed sessions. Check the real transport and test skips. Record attempted, accepted, rejected and retried separately. Never infer acceptance from the presence of a ticket.
2. [Local selection measurements](listener-polling.md) cover the adapter. For release qualification, measure the same King commit on PHP 8.6 with each backend and run the 8.5 baseline separately. Test one connection, 100, 1,000 and 10,000, with 1%, 10% and 100% active. Include churn, descriptor reuse, cancellations, shutdown, timeouts and mixed TCP/QUIC workers. Repeat five times per configuration after warm-up. Record CPU, RSS, throughput, p50/p95/p99 latency, missed wakeups and deadline overruns. Require equivalent results before comparing speed.
3. Check both CPU architectures. A backend switch requires repeatable gains on representative loads without regressions in correctness or tail latency. Publish measurements and review the decision first.
4. Exercise CLI startup, DNS, CA trust, time zones, iconv, HTTP/3, web server, file uploads, and software inventory in both the slim and SQLite-enabled images. Test SQLite persistence in the inference demo. Verify the supported PHP versions against current patched upstream builds.
5. Present removals, migrations and compatibility results to the maintainer. Keep release publication on hold pending explicit approval.

## Sources

- [PHP 8.6 release overview](https://www.php.net/releases/8.6/en.php)
- [PHP 8.6.1 migration notes](https://github.com/php/php-src/blob/php-8.6.1/UPGRADING)
- [PHP polling C API](https://github.com/php/php-src/blob/php-8.6.1/main/php_poll.h)
- King source paths under `extension/src`: `server/http3/listener_api.inc`, `client/session/api/poll.inc`, `awaitable/awaitable.inc`, `client/http1/transport.inc`, `core/introspection/telemetry.inc`.
