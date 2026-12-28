<img align="right" src="crowned-elephant-mascot.jpg" alt="King, the crowned elephant" width="154">

# King · Native networking for PHP

**Serve HTTP/3, HTTP/2 and HTTP/1.1 from one PHP handler.** King runs the network
loop in native code and your application in a pool of PHP workers. While one
worker waits for a database query, the listener keeps accepting connections,
processing QUIC packets and streaming responses to other clients.

[![CI](https://github.com/Intelligent-Intern/king/actions/workflows/ci.yml/badge.svg)](https://github.com/Intelligent-Intern/king/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/Intelligent-Intern/king?display_name=tag)](https://github.com/Intelligent-Intern/king/releases)
[![Docker](https://img.shields.io/badge/Docker-amd64%20%7C%20arm64-1769aa)](https://hub.docker.com/r/intelligentintern/king)
[![License](https://img.shields.io/badge/license-MIT-238636)](LICENSE)

[Run the demo](#run-the-demo) · [Benchmarks](#performance) · [Build from source](docs/runtime-guide.md#build) · [API examples](docs/README.md)

**King 2.0** targets PHP 8.5 and 8.6 NTS on Linux amd64 and arm64. The default Docker image runs PHP 8.5. For PHP 8.6 use `ghcr.io/intelligent-intern/king:php8.6`. SQLite is omitted from the bundled runtimes.

## Run the demo

This is the [entire handler](demo/https/handler.php). A worker loads it once
and calls the returned function for each request.

```php
<?php
declare(strict_types=1);

return static function (array $request): array {
    return [
        'headers' => ['Content-Type' => 'application/json'],
        'body' => json_encode([
            'message' => 'Hello from King',
            'protocol' => $request['protocol'],
            'path' => $request['uri'],
        ], JSON_THROW_ON_ERROR | JSON_UNESCAPED_SLASHES),
    ];
};
```

With Docker, Git, Bash and OpenSSL installed, start the example locally.

```sh
git clone --recurse-submodules https://github.com/Intelligent-Intern/king.git
cd king
./demo/https/run.sh
```

The script generates a one-day local certificate, starts two PHP workers
using the published King 2.0.0 image and binds TCP and UDP to loopback on
port 8443. Once the server prints `READY`, paste the printed curl command
into a second terminal. With HTTP/2 enabled in curl, the response is

```json
{"message":"Hello from King","protocol":"http/2","path":"/hello"}
```

Add `--http1.1` or, with an HTTP/3 build of curl, `--http3-only` to the same
command to switch protocols. Press Ctrl+C in the first terminal to stop.

## Performance

**57,698 HTTP/3 requests per second on one logical CPU.** The same
single-core benchmark measured **55,166 requests/s over HTTP/2**. Both
figures are medians across 100 rounds with a warm connection, eight
concurrent requests and a 64-byte PHP response.

What happens when every request hits PostgreSQL? The Chirper workload
serves a feed of 50 posts with authors on 80% of requests and a single post on the rest.
The choice of encoding changes how much work fits on one application core.

| HTTP/3 response path | King and PostgreSQL on one CPU | One CPU for King, four for PostgreSQL |
| --- | ---: | ---: |
| PDO and JSON | 2,991 req/s | 6,266 req/s |
| Binary rows, IIBIN encoded by King | 7,356 req/s | 17,184 req/s |
| IIBIN encoded by the benchmark's PostgreSQL extension | **7,494 req/s** | **18,470 req/s** |

All 1.44 million database responses matched their reference bytes, with zero
timeouts. These December 2026 measurements used Linux loopback on an Intel
Core i9-13900HX and PHP 8.4.19. See the [transport comparison and p99 latency](docs/server-performance.md)
and [Chirper methodology and results](docs/chirper-benchmark.md#chirper-throughput-with-postgresql-and-iibin).

### Serving traffic alongside idle connections

In a separate PHP 8.6.1 test, the updated listener served **59,573 HTTP/3
requests/s with 40 idle TLS peers connected**, up from 46,870 with the previous
listener. Across 30 paired rounds, throughput rose 15% for HTTP/1.1, 28% for
HTTP/2 and 27% for HTTP/3. [See the workload, latency and raw results](docs/listener-polling.md).

## What you can build

| Use case | King capabilities |
| --- | --- |
| API servers | [TLS virtual hosts](docs/http3.md#running-the-server), TCP certificate reloads, bounded worker queues, request deadlines and automatic worker replacement |
| Streaming and realtime services | [WebSockets](docs/websocket.md), [RTP](docs/rtp.md), file ranges, socket relays and file-backed uploads up to 128 MiB per TCP request |
| Concurrent API clients | [HTTP/1.1](docs/http1.md), [HTTP/2](docs/http2.md), [HTTP/3](docs/http3.md) and [awaitables](docs/async-awaitables.md) for fan-out, deadlines and cancellation |
| Cross-language data pipelines | [IIBIN](docs/iibin.md) schema messages for PHP, JavaScript and Python with lossless unsigned 64-bit values, [database ingestion](docs/db-ingest.md) and [resumable object storage](docs/object-store.md) |
| Distributed services | [Load-aware discovery](docs/semantic-dns.md), [pipeline orchestration](docs/pipeline-orchestrator.md), [autoscaling](docs/autoscaling.md) and [telemetry](docs/telemetry.md) |
| AI integrations | [MCP tools and servers](docs/mcp.md), [inference](docs/inference.md) and [OpenAI-compatible endpoints](docs/openai-compatible-inference.md) |
| Secure transport | [TLS and QUIC configuration](docs/config-session-tls-quic.md), [hybrid key exchange](docs/http3.md) and [post-quantum primitives](docs/pqc.md) with the pinned BoringSSL provider |

## Deploy King

- **Containers** · [Docker images for Linux amd64 and arm64](docs/dockerhub.md) include PHP and the native extension.
- **Source builds** · [Build the extension and pinned QUIC runtime](docs/runtime-guide.md#build) with `./infra/scripts/build-profile.sh release`.
- **Operations** · [Configure the listener](docs/http3.md#running-the-server), [inspect its architecture](docs/http3-server-architecture.md) and [see how PHP 8.6 adaptive polling works on Linux](docs/listener-polling.md).
- **Codec upgrades** · Read the [IIBIN migration guide](docs/iibin.md) before switching JavaScript 1.x clients or stored payloads to the 2.0 schema codec.

[MIT license](LICENSE) · [Source layout](docs/source-layout.md) · [Release history](https://github.com/Intelligent-Intern/king/releases)
