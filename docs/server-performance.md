# Single-core web server measurements, 4 December 2026

King answered a median 55,166 requests/s over HTTP/2 and 57,698 over HTTP/3 for a 64-byte application response. HTTP/2 throughput exceeded the Go reference and Caddy. Node.js and nginx handled more requests in that comparison. King and Go had overlapping interquartile ranges for HTTP/3. At the matched mixed arrival rate King had higher HTTP/3 p99 than Go, Caddy and nginx. These runs do not establish an overall scheduling or production performance advantage.

## Environment

Intel Core i9-13900HX on Linux. All server threads and children were pinned to logical CPU 8. The client used CPUs 12, 14, 16 and 18. The desktop remained in use and CPU frequency was dynamic. The network was IPv4 loopback. The server used PHP 8.4.19 and the LSQUIC 4.12.1 feature build with the locked BoringSSL provider. Reference servers used Go 1.27.4 with quic-go 0.66.0, Node.js 22.14.0, Caddy 2.11.9 and nginx 1.29.8. The client advertised one group and verified the negotiated group, TLS 1.3, ALPN, AES-128-GCM, ECDSA certificate, HTTP status and response bytes. No HTTP/3 fallback was allowed. The host limited the UDP receive buffer available to quic-go. No system settings were changed.

Each of 100 rounds randomized configuration order. Fast runs sent 2,048 requests on one warm connection with concurrency eight. Mixed runs sent 100 requests at 500/s, with 10% 16 KiB responses. King used one PHP worker. Go, Node.js and King used application handlers. Caddy and nginx used static handlers with warmed files. Rate columns give the median and interquartile range. The p99 columns give the median of the per-run p99 values. CPU is summed process-tree time per success during the client invocation, including connection and warmup overhead. RSS sums process RSS and can count shared pages multiple times.

## Warm requests, classical X25519

| Server | Protocol | Successful requests/s [IQR] | Fast p99 ms | Mixed p99 ms | Fast CPU µs/request | Fast RSS MiB |
|---|---|---:|---:|---:|---:|---:|
| king | h2 | 55,166 [46,907–57,227] | 0.345 | 2.208 | 17.87 | 42.5 |
| king | h3 | 57,698 [46,906–62,714] | 0.434 | 2.238 | 16.02 | 42.5 |
| go | h2 | 48,432 [44,425–50,407] | 0.490 | 2.649 | 21.39 | 16.2 |
| go | h3 | 58,787 [52,508–63,531] | 0.482 | 1.919 | 14.06 | 16.2 |
| node | h2 | 60,931 [55,354–67,205] | 0.378 | 2.115 | 16.99 | 88.8 |
| caddy | h2 | 16,611 [15,418–17,205] | 1.239 | 1.542 | 62.84 | 60.4 |
| caddy | h3 | 20,163 [19,114–20,917] | 1.016 | 1.705 | 51.42 | 60.1 |
| nginx | h2 | 67,762 [61,820–74,812] | 0.357 | 1.713 | 10.74 | 12.3 |
| nginx | h3 | 68,310 [64,813–71,947] | 0.421 | 1.587 | 8.69 | 12.3 |

## King fresh connections and warm hybrid throughput

Each handshake row contains 100 new connections. Timing includes TCP connect and TLS or UDP setup and QUIC/TLS. Bytes count TLS records or UDP payloads up to observed handshake completion. They exclude IP headers, later acknowledgements and application traffic. Classical and hybrid sessions used the same ECDSA authentication. Clock ticks are too coarse to interpret individual handshake CPU values.

| Protocol | Group | Handshake ms [IQR] | Handshake p99 ms | Median socket bytes | Warm requests/s [IQR] |
|---|---|---:|---:|---:|---:|
| h2 | X25519 | 0.673 [0.575–0.744] | 3.626 | 1026 | 55,166 [46,907–57,227] |
| h2 | X25519MLKEM768 | 0.900 [0.826–0.972] | 3.511 | 3298 | 53,762 [46,853–57,658] |
| h3 | X25519 | 1.003 [0.849–1.162] | 2.566 | 2532 | 57,698 [46,906–62,714] |
| h3 | X25519MLKEM768 | 1.342 [1.166–1.418] | 2.872 | 4507.5 | 55,395 [46,264–61,173] |

## Scheduling with blocking work

The client scheduled 1,000 arrivals/s. Every twentieth handler waited 10 ms. The remaining requests did no intentional waiting. King used either one or four isolated workers on the same core. Each sample included 100 requests. The right column is the median p99 for requests without an intentional wait, including time queued from scheduled arrival.

| Server | Protocol | All p99 ms | Fast-only p99 ms [IQR] |
|---|---|---:|---:|
| go | h2 | 11.253 | 2.626 [1.549–3.566] |
| go | h3 | 11.462 | 2.341 [1.512–3.333] |
| king | h2 | 11.118 | 10.335 [10.176–10.983] |
| king | h3 | 11.047 | 10.364 [10.078–11.213] |
| king4 | h2 | 10.952 | 2.738 [1.503–3.575] |
| king4 | h3 | 10.901 | 2.722 [1.603–3.449] |
| node | h2 | 11.016 | 2.446 [1.388–3.482] |

All 2,400 transport and 700 scheduling samples completed without recorded errors or timeouts. Results describe the tested concurrency, payloads and local scheduling environment. A capacity claim for a deployed application requires its own handlers, data store, network and latency budget.

## End-to-end qualification

The final Linux build passed 51 native PHPTs, 18 build and loader contract tests, and three tests in the separate build without the PQC provider. An independent Chromium process with a fresh profile completed 16/16 visits per protocol for HTTP/3, HTTP/2 and HTTP/1.1. The PostgreSQL two-node exercise passed live delivery, replay, tenant isolation, duplicate handling, write failure and broker backpressure checks.

HTTP/3 now releases the read side of completed persistent streams. A regression test reuses one connection beyond its initial stream credit, and 2,048-request samples exercise repeated stream turnover. Accepted native TCP connections disable Nagle buffering. The locked LSQUIC upgrade retains the BoringSSL pin and increases the default bounded allowance for buffered handshake CRYPTO frames, addressing the browser failure seen with 4.9.0. [Upstream LSQUIC release](https://github.com/litespeedtech/lsquic/releases/tag/v4.12.1).

[Reproduction and methodology](../tests/server-bench/README.md) · [Raw transport samples](../tests/server-bench/results/2026-12-04-main.csv) · [Raw scheduling samples](../tests/server-bench/results/2026-12-04-wait.csv).

The [Chirper database workload](chirper-benchmark.md) measures the application from the Laravel Rust comparison on the same core, including sustained HTTP/3 traffic.
