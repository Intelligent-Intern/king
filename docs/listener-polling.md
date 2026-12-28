# Adaptive listener polling

King uses one event loop for QUIC, TLS peers, PHP workers and streaming
sources. On Linux with PHP 8.6 and epoll support, the listener selects between
direct `poll()` and the PHP C polling API. PHP 8.5, other platforms and
single-session calls keep direct polling. No new configuration is required.

## Measured impact on a running server

With 40 idle TLS connections open, an additional busy client completed
**27% more HTTP/3 requests per second** with the updated listener. The
comparison includes the new stream iteration and socket handling as well as
adaptive polling. It does not isolate a single change.

| Protocol | Previous req/s | Updated req/s | Change | Previous / updated p99 ms |
| --- | ---: | ---: | ---: | ---: |
| HTTP/1.1 | 8,309 | 9,529 | +14.7% | 0.473 / 0.333 |
| HTTP/2 | 42,032 | 53,846 | +28.1% | 0.325 / 0.295 |
| HTTP/3 | 46,870 | 59,573 | +27.1% | 0.363 / 0.347 |

[Thirty paired rounds](../tests/listener/loopback-2026-12-28.csv) on
28 December 2026 after one warm-up round. Medians of per-round throughput
and p99. All 551,520 measured requests returned the expected 64-byte body.
Linux x86-64, Intel Core i9-13900HX, PHP 8.6.1 NTS, one PHP worker per
server. Both servers and their workers used logical CPU 8. Clients ran on
separate cores. Server order alternated each round. The baseline uses the
server sources from 9e3167e8 with the same PHP compatibility changes as the
updated build. The servers ran one workload at a time on IPv4 loopback.

HTTP/1.1 used 1,000 sequential requests over one TLS connection with Python
http.client. HTTP/2 and HTTP/3 used the [Go client](../tests/pqc/transport-peer/cmd/server-bench/main.go)
in fast mode with 4,096 requests and concurrency eight per connection.
Each server held 40 additional idle HTTP/1.1 TLS peers throughout the run.
The QUIC client reported a 416 KiB receive buffer on this host. Compare
within a row, since the clients and concurrency differ between protocols.

## How the listener decides

1. Start with direct polling. Below 32 array slots, keep it. The array
   includes listener, worker, TCP and relay descriptors. A negative fd
   reserves a position without registering a socket.
2. After 32 consecutive waits with at most one eighth of slots ready, create
   a level-triggered epoll context. Reuse it across requests.
3. When at least one quarter of slots are ready, pause epoll. A change to
   more than one eighth of the interest masks also triggers direct polling
   before issuing many kernel updates. Resume after eight sparse waits.
   Retire the unused context after 128 direct waits.
4. On backend failure, fall back to direct polling for 128 waits before
   reconsidering promotion. A failed wait retries with zero timeout so the
   caller's deadline is never spent twice. Signals return to the listener.

The listener uses an explicit descriptor token in `event.data`. Linux shares
storage between the event pointer and descriptor. A compacted array therefore
needs a new position map, while unchanged registrations stay in the kernel.
Before closing a socket, King removes its registration even during a pause.
The next connection can safely reuse the same number.

Each TCP peer has a bit mask for streams with attached sources. The listener
visits those streams in slot order during both collection and dispatch.
Regular files get one bounded read per tick without entering epoll. Socket
relays retain read and write backpressure. TCP admission remains at 64 peers.
Linux creates listener sockets, accepted sockets and temporary upload files
with close-on-exec set from the start.

## Polling cost

[Five paired runs](../tests/listener/polling-2026-12-28.csv), each with 100
warm-up ticks and 10,000 timed ticks per case on logical CPU 4. Each tick
constructs the array of 64 TCP sockets, waits without blocking and verifies
every readiness flag. Times are medians, in microseconds per tick.

| Writable sockets | Direct CPU | Adaptive CPU | Direct / adaptive p99 wall |
| --- | ---: | ---: | ---: |
| One fixed | 1.124 | 0.272 | 1.593 / 0.272 |
| One rotating each tick | 1.146 | 0.588 | 1.816 / 0.617 |
| All for three ticks in every 40, otherwise one | 1.127 | 0.512 | 1.381 / 1.201 |
| All continuously | 1.142 | 1.156 | 1.621 / 1.267 |
| One, replacing a watched socket every 40 ticks | 1.114 | 0.304 | 1.237 / 1.536 |

In the replacement case the test rotates through 65 established sockets.
Reindexing adds a small p99 cost. It registered 64 initial sockets and 252
replacements across the warm-up and timed ticks, using one context.
Connection setup, TLS and application handling are outside this microbenchmark.

## Reproduce and monitor

Use a Linux PHP 8.6 CLI with matching headers. Set PHP_BIN and PHP_CONFIG
if they are outside PATH. Pick a logical CPU available to your process.

```sh
tests/listener/run.sh
taskset -c 4 tests/listener/run.sh --benchmark
```

The native checks cover interest changes, timeouts, reordered slots, exact fd
reuse, dense bursts, retirement, duplicate descriptors and backend recovery.
The HTTPS integration test in `extension/tests/820-server-tcp-vhosts.phpt`
also streams a file with 40 connected peers, bursts requests and replaces peers.

When metrics are enabled, `king.server.poll.contexts` counts newly created
contexts, `king.server.poll.pauses` counts switches to direct polling,
`king.server.poll.registrations` counts additions and
`king.server.poll.fallbacks` counts backend failures. Frequent pauses
with few new contexts indicate reuse across bursts.
