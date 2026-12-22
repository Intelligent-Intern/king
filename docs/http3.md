# HTTP/3

HTTP/3 uses QUIC and returns additional transport and TLS ticket metadata.
Procedural code uses `king_http3_request_send()` and
`king_http3_request_send_multi()`. OO code uses `King\Client\Http3Client`.

## Running the server

Start the CLI service with a numeric bind address, a port, the name on the TLS certificate and a PHP file that returns a request handler. The CLI and its workers need the King extension in their PHP configuration. The service uses the LSQUIC build and PCNTL. Set the certificate paths in the CLI's `php.ini`:

```ini
king.tls_default_cert_file=/etc/king/tls/fullchain.pem
king.tls_default_key_file=/etc/king/tls/private.key
```

```sh
bin/king-webserver 0.0.0.0 8443 www.example.com /srv/king/handler.php
```

With those settings the service listens on UDP only. A compatible client must know that the host offers HTTP/3, and UDP must be reachable. For clients that start on TCP or cannot use UDP, opt into one or both HTTPS fallback protocols in the same CLI configuration:

```ini
king.tcp_server_http2_fallback=1
king.tcp_server_http1_fallback=1
```

Each switch defaults to `0`. The two protocols share one TCP socket on the same numeric port as UDP. Both require `king.tcp_enable=1`; HTTP/2 also requires `king.http2_enable=1`. The service rejects contradictory settings. Successful fallback responses advertise the UDP service by default. To suppress that announcement, set `king.http_advertise_h3_alt_svc=0`. See [HTTP/3 endpoint discovery](https://www.rfc-editor.org/rfc/rfc9114.html#section-3.1).

An optional fifth argument names a **trusted local PHP configuration file**. It may return an array or a `King\Config` instance. For example, `return new King\Config(['tcp.server_http2_fallback' => true]);` enables just HTTP/2 on top of the installation defaults. Userland overrides require the existing `king.security_allow_config_override` permission. Setting the flags directly in the system INI works with overrides disabled.

The TLS 1.3 group policy defaults to `preferred`. Set `king.tls_server_pqc_policy=required` to require fresh X25519MLKEM768 key exchange on HTTP/3 and every enabled TCP fallback. See [server policy](pqc.md#native-web-server-policy) for resumption, early data and certificate behaviour.

### Native TLS over TCP

In mixed mode, King owns both sockets in the same network process. It terminates TLS 1.3 with the configured server certificate. ALPN selects an enabled protocol. A client without ALPN can use HTTP/1.1 only when it is enabled. Both TCP protocols feed the same bounded request queues and PHP workers as QUIC. The handler receives `http/1.1`, `http/2` or `http/3` in the `protocol` field. The TCP service checks the request authority against the selected TLS host and accepts the optional listener port. Direct HTTP/3 retains its existing authority handling.

The LSQUIC build detects two optional C libraries at configure time. Install the system development package for the desired protocol before building King: `libnghttp2-dev` for HTTP/2 and `libhttp-parser-dev` for HTTP/1.1 on Ubuntu. Dynamically linked builds also need the corresponding runtime libraries. A requested protocol whose parser was absent at build time causes an explicit startup error. The native three-argument HTTP/3 listener API stays UDP-only. Passing the server name as the fourth argument opts the listener into the configured server fallbacks.

Persistent HTTP/3 listeners give each admitted request stream 60 seconds to
finish sending headers and body. Progress and activity on other streams do
not extend that deadline. Expiry closes the individual stream, releases its
application buffers and admission slot, and increments
`king.server.request_read_timeout` when metrics are enabled. Completed uploads
leave the read timer before entering the worker queue.

`READY` means the requested sockets are bound and the PHP workers have loaded their bootstrap. A port conflict fails startup and releases the other socket. The TCP network loop currently admits up to 64 connections, with a ten-second handshake deadline and a sixty-second idle timeout. A stream unfinished after sixty seconds expires its connection. Active connections serving successive requests can stay open. HTTP/1.1 supports sequential keep-alive and pipelined requests in order. HTTP/2 supports multiplexed streams and cancellation. The TCP fallback serves HTTP requests with origin-form targets. An HTTP/1.1 handler can accept a WebSocket upgrade as described below. CONNECT and HTTP/2 Extended CONNECT remain unsupported.

#### TCP virtual hosts and certificate rotation

Set `KING_SERVER_TCP_HOSTS` to a private JSON file. The primary server name still comes from the command line. Each additional DNS name uses the primary certificate when its value is null, or its own PEM pair.

```json
{
  "www.example.org": null,
  "api.example.org": {"cert": "/run/tls/api.pem", "key": "/run/tls/api.key"}
}
```

With a map configured, TCP clients must supply a recognized SNI name. A different HTTP authority receives 421. The map accepts up to 128 additional names. Each certificate must cover the corresponding host. After installing renewed files, send SIGHUP to the network process. It validates a complete replacement table before publishing it. Failed reloads retain the previous table. Existing connections stay open. This signal only reloads TCP certificates. A deployment exposing QUIC must handle its separate certificate lifecycle.

#### TCP workers

Set `KING_SERVER_TCP_ONLY=1` (or pass `tcpOnly: true` to `king_http3_server_open`) when a separate service owns the UDP port. The listener then binds only TCP, omits HTTP/3 advertisements and requires a server name and at least one TCP protocol. The default continues to bind UDP.

The request field `remote_addr` is the TCP peer address. Apply trusted proxy rules separately. To send several cookies, return an ordered list under one `Set-Cookie` key in the response headers.

Set `KING_SERVER_TCP_BODY_DIR` to a private directory owned by the listener with mode 0700 and accessible to the workers. Large request bodies spill into mode-0600 files when the memory budget is exceeded. The handler receives an empty `body`, a `body_file` path and a byte count in `body_length`. Consume the file during the request. The listener unlinks it at stream teardown, including on cancellation. Limit uploads at the application boundary as well. The listener caps each upload at 128 MiB and total spooled data at 512 MiB. Use a dedicated, size-limited filesystem. Without this option the in-memory limit still applies.

A worker can transfer one open descriptor to the listener using the Unix worker socket. Choose exactly one response body type.

- `body` carries a string.
- `body_stream` carries a readable regular file from its current offset to EOF. Open it in binary mode without filters or buffered reads. The listener determines the remaining length and sends bounded chunks. For a byte range, seek to the start, then pass the number of bytes as `raw_length` (0 through 4294967294). Lengths beyond EOF are rejected.
- `raw_socket` carries an unbuffered plaintext stream socket delivering only entity bytes until EOF. Strip upstream HTTP framing first. Avoid TLS wrappers and unread buffered bytes. Pass `raw_length` (0 to 4294967294 bytes) when the entity length is known. A short read ending in EOF aborts the transfer.
- For a validated HTTP/1.1 request with `websocket` set, the handler may return only `websocket_socket` with a connected plaintext upstream after validating authorization, origin and the upstream upgrade. Do not negotiate extensions or subprotocols. The listener generates the client handshake and relays frames in both directions. The endpoint remains responsible for frame validation and keepalives.

Descriptor handoff requires worker mode. The listener applies backpressure to the upstream while a client is slow. The upload directory, host map and descriptor responses apply to the TCP listeners only.

### Example with HTTP/1.1 and HTTP/2 only

Enable both TCP protocols in the PHP CLI configuration together with the certificate settings above.

```ini
king.tcp_enable=1
king.http2_enable=1
king.tcp_server_http1_fallback=1
king.tcp_server_http2_fallback=1
```

Save this handler as `/srv/king/handler.php`. It reports the received size without returning the temporary path to the client.

```php
<?php
return static function (array $request): array {
    $bytes = isset($request['body_file'])
        ? $request['body_length']
        : strlen($request['body'] ?? '');
    return [
        'status' => 200,
        'headers' => ['Content-Type' => 'text/plain'],
        'body' => "Received $bytes bytes\n",
    ];
};
```

Run the following commands as the listener user. Choose a directory on a filesystem with an upload quota.

```sh
install -d -m 0700 /srv/king/uploads
KING_SERVER_TCP_ONLY=1 KING_SERVER_TCP_BODY_DIR=/srv/king/uploads \
  bin/king-webserver 0.0.0.0 8443 www.example.com /srv/king/handler.php
```

The embedded API accepts the same settings through the optional `tcpHosts`, `tcpBodyDirectory` and `tcpOnly` arguments of `king_http3_server_open()`. Call `king_http3_server_reload_tcp_tls($listener, $config, $tcpHosts)` in the network process to apply a complete host map. Check the return value before reporting success. On failure, read `king_get_last_error()`. Existing three- and four-argument calls keep their original defaults.

## Persistent HTTP/3 listener

The LSQUIC build exposes a process-local listener with an exclusive UDP socket. Open it once with the existing server certificate and key configuration. Each poll drives QUIC timers and socket I/O and can dispatch a completed request. The timeout bounds the socket wait in milliseconds. An inline handler executes synchronously and can extend the call. For blocking application code, start a worker pool before polling.

```php
$listener = king_http3_server_open('127.0.0.1', 8443, [
    'tls_default_cert_file' => __DIR__ . '/cert.pem',
    'tls_default_key_file' => __DIR__ . '/key.pem',
]);
if ($listener === false) {
    throw new RuntimeException(king_get_last_error());
}

$handler = static fn (array $request): array => ['status' => 200, 'body' => 'OK'];
pcntl_async_signals(true);
$running = true;
pcntl_signal(SIGTERM, static function () use (&$running) { $running = false; });
try {
    while ($running) {
        if (!king_http3_server_poll($listener, $handler, 100)) {
            throw new RuntimeException(king_get_last_error());
        }
    }
} finally {
    king_http3_server_close($listener);
}
```

The example requires CLI PHP with PCNTL. Close between polls to release the port and terminate active connections. A handler receives the method, URI, normalized target fields, headers and body. It returns an array with optional status, string headers and string body. The persistent listener accepts overlapping streams. Each connection queues completed requests in FIFO order. Each poll can dispatch one request, rotating between ready connections. A partially received request waits for its own FIN. Current admission limits are 64 active streams per connection, 128 per listener and 16 MiB of buffered request body data per listener. The configured QUIC stream limit and 1 MiB per-request limit also apply. The request array exposes no WebSocket session handle. Cluster-wide event delivery is a separate application concern.

### PHP worker mode

The CLI supervisor opens the listener as above, starts its pool and waits for every worker to load the application. Each worker executes a fresh PHP CLI and loads the bootstrap once. Configure King and the application's extensions in the workers' CLI INI. Workers inherit the supervisor's environment and OS identity. Supervisor command-line `-n` and `-d` switches are local to that invocation.

```php
// handler.php
return static function (array $request): array {
    return ['status' => 200, 'body' => $request['body']];
};
```

```php
// Supervisor, after opening $listener and installing the stop handler above
try {
    if (!king_http3_server_start_workers($listener, __DIR__ . '/handler.php', 2)) {
        throw new RuntimeException(king_get_last_error());
    }
    while ($running) {
        if (!king_http3_server_poll($listener, null, 100)) {
            throw new RuntimeException(king_get_last_error());
        }
    }
} finally {
    king_http3_server_close($listener);
}
```

Omitting the count uses `king.cluster_workers`, with two workers when it is zero. The pool supports 1–16 processes and requires the POSIX close-from spawn action. The verified platform is Linux with glibc. A failed startup releases the partial pool. The configured supervisor owns child reaping.

Each worker handles one request at a time. The listener polls its UDP socket and private worker sockets together, including while every worker is busy. IPC preserves binary bodies and limits each transfer to 64 KiB per ready socket per poll. Each frame has a 2 MiB limit, each response body has a 1 MiB limit, and responses retained by streams share a 16 MiB frame-size budget. One job has 30 seconds from dispatch. Cancellation detaches its stream immediately and the worker becomes available when it finishes.

Completed requests can wait for a worker for one second. A connection can have up to 16 waiting requests and the listener can have up to 64. Admission at either limit or expiry in the queue yields HTTP 503. Queue time starts when the complete request is available. The supervisor must continue calling `poll` to enforce deadlines. Queued cancellations remove the request from both the dispatch and timeout queues. The per-connection rotation applies whenever a worker becomes available.

| Condition | Result for the request | Worker |
| --- | --- | --- |
| Handler throws or returns an invalid response | 500 | Continues serving |
| Worker exits during a job | 502 | Eligible for replacement |
| Job reaches its 30-second execution deadline | 504 | Terminated and eligible for replacement |
| All workers are unavailable or bootstrapping | 503 | Listener continues servicing QUIC |

A worker may commit a write before it exits. King therefore never retries its in-flight request. Replacement uses the original bootstrap and the supervisor's restart settings at pool startup. By default, each slot gets up to 10 attempts in a 60-second window. `king.cluster_restart_crashed_workers=0` or `king.cluster_max_restarts_per_worker=0` disables replacement. `king.cluster_restart_interval_sec` controls the window (minimum one second). The supervisor allows at least 100 ms between failure and replacement. A replacement has five seconds to signal readiness through its private IPC socket. A failed bootstrap counts toward the slot's budget. After exhausting the budget the slot waits for its next window. Shutdown closes IPC, allows a shared 200 ms grace period, terminates remaining workers and reaps them.

On the tested Linux build the TLS ticket cache uses a versioned shared-memory object, a robust process-shared mutex and open-file-description leases. If a lock owner dies, the next holder erases the potentially incomplete ticket state. Normal exits preserve tickets while another process is attached. The final clean detach erases the tickets and leaves the empty shared-memory inode for concurrent and future opens. The first process after a complete crash clears stale state on attachment. Upgrading from the previous ring format starts with an empty ticket cache.

## Function, Example 1: Single HTTP/3 Request

```php
<?php
$response = king_http3_request_send(
    'https://invoice-api.internal.local/v1/status',
    'GET',
    ['accept' => 'application/json'],
    null,
    [
        'timeout_ms' => 2500,
        'ca_file' => __DIR__ . '/certs/ca.pem',
    ]
);

if ($response === false) {
    throw new RuntimeException(king_get_last_error());
}

printf(
    "status=%d resumed=%s lost=%d\n",
    $response['status'],
    ($response['tls_session_resumed'] ?? false) ? 'yes' : 'no',
    $response['quic_packets_lost'] ?? 0
);
```

## Function, Example 2: HTTP/3 Multiplex

```php
<?php
$responses = king_http3_request_send_multi([
    [
        'url' => 'https://invoice-api.internal.local/v1/invoices/INV-1001',
        'method' => 'GET',
        'headers' => ['accept' => 'application/json'],
    ],
    [
        'url' => 'https://invoice-api.internal.local/v1/invoices/INV-1001/events',
        'method' => 'GET',
        'headers' => ['accept' => 'application/json'],
    ],
], [
    'timeout_ms' => 4000,
    'ca_file' => __DIR__ . '/certs/ca.pem',
]);

if ($responses === false) {
    throw new RuntimeException(king_get_last_error());
}

foreach ($responses as $response) {
    echo $response['status'] . ' ' . ($response['stream_kind'] ?? 'h3') . PHP_EOL;
}
```

## OO, Example 1: Http3Client

```php
<?php
use King\Client\Http3Client;
use King\Config;

$client = new Http3Client(new Config([
    'tls.ca_file' => __DIR__ . '/certs/ca.pem',
    'quic.ping_interval_ms' => 500,
]));

$response = $client->request('GET', 'https://invoice-api.internal.local/v1/status');
echo $response->getStatusCode() . PHP_EOL;

$client->close();
```

## OO, Example 2: Cancelable HTTP/3 Call

```php
<?php
use King\CancelToken;
use King\Client\Http3Client;
use King\Config;

$cancel = new CancelToken();
$client = new Http3Client(new Config([
    'tls.ca_file' => __DIR__ . '/certs/ca.pem',
]));

$awaitable = $client->requestAsync(
    'POST',
    'https://invoice-api.internal.local/v1/reports',
    ['content-type' => 'application/json'],
    json_encode(['from' => '2026-01-01', 'to' => '2026-01-31'], JSON_THROW_ON_ERROR),
    $cancel
);

if (!$awaitable->poll(100)) {
    $cancel->cancel();
    $awaitable->cancel();
}

if (!$awaitable->isCancelled()) {
    $response = $awaitable->await(3000);
    echo $response->getBody() . PHP_EOL;
}

$client->close();
```

## Decoded header resource limits

The locked and tested runtime is LSQUIC 4.12.1. The compile-time minimum for alternative builds is 4.9.0. Chromium handshakes can exceed the older runtime’s CRYPTO frame buffer. The server and client enforce a cumulative
128 KiB field-section budget while receiving headers, before retaining each
field. The charge is the decoded name length plus value length plus 32 bytes
per field, including duplicates and pseudo-headers (RFC 9114, section 4.2.2).
The budget is not reset for another header block on the same request/response.

QPACK scratch allocations are independently bounded before allocation to the
field-section ceiling and the LSXPACK length representation. The scratch buffer
is reused rather than retained for each repeated reference. LSQUIC buffers at
most one completed header set per server stream and two per client stream
awaiting application processing, preserving interim-response buffering.
`header_bytes` telemetry continues to count decoded name/value bytes only.

Dependency archives and build caches use fixed version and commit identities;
the LSQUIC bootstrap and runtime admission do not compute content checksums.
