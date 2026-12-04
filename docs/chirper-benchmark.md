# King and Laravel Rust on the Chirper application, 4 December 2026

King served 6,990 successful database-backed requests/s over HTTP/3 and 7,521 over HTTP/2. For a small 64-byte PHP reply it sustained a median 65,114 requests/s over HTTP/3 across three 750,000-request samples. All runs recorded zero invalid responses and timeouts.

One application core on the i9-13900HX (logical CPU 8) handled HTTP, application code and JSON generation. MySQL 8.4.13 used separate CPUs 14, 16, 17 and 18. Load generation used CPUs 2, 4, 6 and 12 on IPv4 loopback. This was the same desktop used for the earlier test, under normal background activity.

The reference server used the existing Laravel Rust release binary. The fresh database ran its two original migrations to create 200 posts and ten authors. The mix is 80% paginated list requests returning 50 posts and 20% detail requests. King uses a SQL join, a separate count for list requests, and a PDO connection per worker. The Rust implementation uses its ORM and a connection pool. Both query the database on each application request. Independent preflight compared status, JSON and pagination on all 103 paths, normalizing the port in absolute URLs. The original wrk test checks status and membership in the preverified body set. The native HTTP/2 and HTTP/3 client additionally checks the exact body expected for each requested path. [Reference source and migrations](https://github.com/laravel/laravel-framework-benchmarking-2026/tree/c506879610e97635bfc5c197125fce49c95023a2).

## Original wire workload repeated

HTTP/1.1 over plaintext loopback, 32 connections, wrk 4.1.0, warmup, three alternating twelve-second runs. PHP 8.4.28 without OPcache or JIT. The King module is the feature worktree build on base 5ccd7ae7, SHA-256 c3730e4eda2b5f41967e5cf71ea03f865e56e621f5b93aa2813bab8772da4c6b. This test invokes the compatible one-shot HTTP/1 listener on the current King binary. The four-process variant shares the listener using SO_REUSEPORT and all processes share CPU 8.

| Server | Route | Workers or processes | Connection | Median successful req/s | Range | Median p99 ms | Errors |
|---|---|---:|---|---:|---:|---:|---:|
| king | /up | 1 | close | 19,006 | 18,434–19,017 | 1.93 | 0 |
| rust | /up | 1 | close | 34,709 | 33,579–34,931 | 1.38 | 0 |
| king | /json | 1 | close | 18,445 | 17,872–18,580 | 2.35 | 0 |
| king | /api/v1/chirps | 1 | close | 3,094 | 2,875–3,167 | 19.04 | 0 |
| rust | /api/v1/chirps | 1 | close | 4,234 | 4,122–4,325 | 11.83 | 0 |
| rust | /api/v1/chirps | 1 | keep-alive | 4,745 | 4,640–4,759 | 10.22 | 0 |
| king | /api/v1/chirps | 4 | close | 5,989 | 5,986–6,017 | 15.40 | 0 |

## Same application through the new native TLS server

Four PHP workers plus the native network loop shared CPU 8. Four verified TLS 1.3 connections carried eight concurrent streams each. Each protocol completed 80,000 requests per run, three runs per protocol. Timings include launching the four clients, certificate verification and checking all response bytes. Rates below use total correct responses divided by wall time across clients. Tail latency is shown as the range of the individual client p99 measurements. These profiles differ from plaintext HTTP/1 in transport, client and connection reuse.

| Protocol | Median successful req/s | Range | Client p99 range, ms | Verified responses | Errors |
|---|---:|---:|---:|---:|---:|
| h2 | 7,521 | 7,418–7,692 | 6.90–8.41 | 240,000 | 0 |
| h3 | 6,990 | 6,989–7,006 | 7.19–8.44 | 240,000 | 0 |

## Small HTTP/3 response over longer batches

The same four-worker native server returned a 64-byte body from PHP without querying the database on this route. One warm connection carried eight simultaneous streams. Each run checked 750,000 responses for status and exact content. TLS used the classical X25519 group and the same ECDSA identity as the native database runs.

| Run | Successful req/s | Seconds | p99 ms | Verified responses | Errors |
|---:|---:|---:|---:|---:|---:|
| 1 | 65,557 | 11.44 | 0.276 | 750,000 | 0 |
| 2 | 63,587 | 11.79 | 0.302 | 750,000 | 0 |
| 3 | 65,114 | 11.52 | 0.275 | 750,000 | 0 |

[Reproduction instructions](../tests/server-bench/README.md#chirper-application-workload) · [Raw measurements](../tests/server-bench/results/2026-12-04-chirper.json) · [100-round transport comparison](server-performance.md).

## Chirper throughput with PostgreSQL and IIBIN

On 4 December 2026, the King development build served the Laravel Rust Chirper workload on an Intel Core i9-13900HX with PHP 8.4.19 and PostgreSQL 16.15. Four HTTP/3 connections carried up to eight concurrent requests each. Of the requests, 80% returned 50 posts with their authors and 20% returned one post. Every request queried the database.

| Encoding path | King and PostgreSQL share one logical CPU | One logical CPU for King, four for PostgreSQL |
| --- | ---: | ---: |
| PDO with JSON | 2,991 req/s | 6,266 req/s |
| Binary database rows, IIBIN encoded in King | 7,356 req/s | 17,184 req/s |
| IIBIN encoded in the Chirper PostgreSQL extension | **7,494 req/s** | **18,470 req/s** |

Each cell is the median of six 40,000-request samples. All 1,440,000 responses matched the reference bytes for their URL, with zero timeouts. For database-side IIBIN, throughput ranged from 7,273 to 7,929 req/s on the shared CPU and from 17,149 to 19,814 req/s with separate CPUs. The PostgreSQL extension is a benchmark adapter for this schema.

With the original plaintext HTTP/1.1 `wrk` profile (32 connections, connection close, three 12-second samples), King with PostgreSQL/IIBIN served **5,003 req/s** on one application CPU and separate database CPUs. All 181,202 timed responses passed validation. The earlier Laravel Rust run with MySQL/JSON reached **4,234 req/s** under the same connection policy. The database, queries and wire encoding differ between these stacks.
