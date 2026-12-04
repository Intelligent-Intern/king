# Single-core server comparison

Run from the King repository root on Linux. Use a release build with the locked LSQUIC/BoringSSL runtime and the native nghttp2 and HTTP/1 parsers. Build the client and Go reference server from the existing transport peer module. Test dependencies are Go 1.27.4, Python 3, OpenSSL, PHP CLI, Node.js, Docker and taskset. Chromium is optional for browser checks. The benchmark binds temporary loopback ports. No running service needs to be reconfigured.

```sh
out=$(mktemp -d)
(cd tests/pqc/transport-peer && GOTOOLCHAIN=go1.27.4 go build -mod=readonly -o "$out/server-bench" ./cmd/server-bench)
export KING_LSQUIC_LIBRARY="$PWD/.cache/king/lsquic/runtime/prefix/lib/liblsquic.so"
python3 tests/server-bench/run.py --bin "$out/server-bench" --output "$out/main.csv" \
  --php php8.4 --cpu 8 --clients 12,14,16,18 --rounds 100 \
  --caddy caddy@sha256:003a97808e781aa9f7e75cc2f43d34d461099031faf5e20faefb9f61126836f0 \
  --nginx nginx@sha256:5616878291a2eed594aee8db4dade5878cf7edcb475e59193904b198d9b830de
python3 tests/server-bench/run.py --bin "$out/server-bench" --output "$out/wait.csv" \
  --php php8.4 --cpu 8 --clients 12,14,16,18 --rounds 100 --rate 1000 --wait
python3 tests/server-bench/summarize.py "$out/main.csv"
python3 tests/server-bench/summarize.py "$out/wait.csv"
```

Choose available logical CPUs using the host topology. Keep the server and its descendants on one CPU and the client on distinct physical cores. The HTTP client opens one connection, validates the certificate, TLS version, cipher, group and ALPN, warms eight requests, then checks the HTTP status and **every response byte**. Each measured request has a three-second timeout. There is no implicit fallback between protocols. With eight outstanding requests the comparison stays within King's per-connection admission limit. A new measured sample starts on a new connection. Server processes remain warm. Every round shuffles the order with a fixed seed.

* **fast** — 2,048 requests returning 64 bytes with up to eight in flight. Rate is successful responses divided by elapsed time. The fast runs measure short batches at fixed concurrency.
* **mixed** — 100 scheduled arrivals at 500 requests/s. Every tenth response is 16 KiB, the rest are 64 bytes. Latency starts at the planned arrival, including client backlog. The reported p99 is measured per round. Summaries show the median of those p99s.
* **wait** — 100 arrivals at 1,000 requests/s, with every twentieth application handler waiting 10 ms. PHP uses a worker, Go sleeps the goroutine and Node.js uses a timer. The output also records p99 for requests without an intentional delay. King runs with one and four PHP workers, both constrained to the same single server CPU. This measures the effect of worker availability on unrelated requests.
* **handshake** — one fresh King handshake per sample, with either X25519 or X25519MLKEM768 as the only group offered. All cases authenticate the same ephemeral ECDSA certificate. The timer measures client-observed connection establishment. For TCP it includes connect and TLS, for UDP it includes socket setup and QUIC/TLS. Socket byte counts include TLS records or UDP payloads observed up to client handshake completion. They exclude IP/transport headers, later acknowledgements, connection shutdown and application requests. The QUIC counting wrapper uses the generic UDP path for these four handshake comparisons. Throughput clients use the native UDP socket.
* Server CPU time covers the process tree during the client invocation, including the handshake and eight warm-ups. Linux clock ticks are coarse for individual samples. Aggregate CPU seconds across runs before dividing by successful requests. RSS is the sum of resident pages across the server processes, sampled after each run. Shared pages can be counted more than once.
* Caddy and nginx serve the same response bytes from warmed files through their normal static handlers. Go, Node.js and King answer from application handlers. Node.js is represented by its built-in HTTP/2 server. QUIC runs use IETF v1. All timed comparisons validate TLS 1.3 and AES-128-GCM. The ordinary throughput comparison forces X25519 consistently. King's two additional warm-throughput profiles negotiate the hybrid group.

Pass `--browser /path/to/chrome-headless-shell --browser-checks 16` to check a fresh browser profile over HTTP/3, HTTP/2 and HTTP/1.1 sixteen times each. The server embeds the actual request protocol in the page checked by Chromium. The browser resolves the test hostname to IPv4 loopback and trusts only the test certificate's public key via a process-local SPKI exception. Browser startup is outside timed samples. See the [measured results](../../docs/server-performance.md).

For a local application workload the Go client accepts `-mode fast -workload fixtures.json`. The JSON object contains `Paths`, an ordered array of request paths to cycle through, and `Bodies`, a map from each path to its expected response body. The client verifies the response for that exact path. Generate fixtures from an independent reference implementation before the timed run. Each client invocation uses one verified connection. Running four clients with eight streams each exercises 32 concurrent requests on four connections.

## Chirper application workload

Build the Laravel Rust executable from the [original benchmark source](https://github.com/laravel/laravel-framework-benchmarking-2026/tree/c506879610e97635bfc5c197125fce49c95023a2), under `laravel-rust/`, using `cargo build --release --locked`. The reproduction driver uses its migrations and validates the paginated JSON responses and author relations before timing the two implementations.

Use Linux with the CPU topology described in the report, PHP 8.4 with PDO MySQL, Python 3 with requests, wrk 4.1.0, Docker, ripgrep and the Go client built above. The driver starts a temporary MySQL 8.4.13 container on loopback, uses TCP ports 41831–41834 and UDP port 41834, and prints its output directory. Set `PHP_BIN`, `PDO_EXT_DIR` or `WRK_BIN` to select alternative local installations.

```sh
export RUST_BIN="/absolute/path/to/laravel-rust/target/release/chirper-laravel-rust"
export CLIENT_BIN="$out/server-bench"
bash tests/server-bench/chirper/run.sh
```

The same run measures plaintext HTTP/1.1 at 32 connections and the native service with TLS over four multiplexed HTTP/2 or HTTP/3 connections. Each server and its PHP workers share CPU 8. The database and clients use separate cores. The final three runs send 750,000 small HTTP/3 requests apiece on one warm connection. [Chirper results](../../docs/chirper-benchmark.md).
