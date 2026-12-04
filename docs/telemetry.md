# Telemetry

Telemetry records spans, metrics, and logs and can propagate trace context.
The native API is procedural `king_telemetry_*`. A native OO class is not
exported yet; the OO examples are userland adapters.

## OTLP numeric precision

OTLP gauge values, histogram sums, summary sums, and summary latest values use
lossless double serialization. Unix timestamps recorded as gauges retain their
seconds and fractional seconds instead of being rounded to six significant
digits. Serialization is independent of PHP's `precision` and
`serialize_precision` settings. The `timeUnixNano` timestamp strings and integer
counter encoding are unchanged. Non-finite doubles use the ProtoJSON strings
`"NaN"`, `"Infinity"`, and `"-Infinity"`.

## Internal Layout

The telemetry runtime lives under `extension/src/telemetry/` with public
contracts exported through `extension/include/telemetry/index.h`. Its PHP
arginfo and function-table entries live under `extension/include/telemetry/`
and are consumed by the extension bootstrap through
`extension/include/php_king/`.
Server-side telemetry bootstrap entry points such as
`king_server_init_telemetry()` are registered through the server binding
metadata under `extension/include/server/`.

## Function, Example 1: Span, Metric, Log

```php
<?php
king_telemetry_init([
    'service_name' => 'invoice-platform',
    'exporter' => 'otlp',
    'endpoint' => 'http://127.0.0.1:4318',
]);

$span = king_telemetry_start_span('invoice.receive', [
    'tenant_id' => '42',
    'invoice_id' => 'INV-1001',
]);

king_telemetry_record_metric('invoice_received_total', 1, ['tenant' => '42']);
king_telemetry_log('info', 'invoice received', ['invoice_id' => 'INV-1001']);

king_telemetry_end_span($span, ['status' => 'accepted']);
$flush = king_telemetry_flush();

var_dump($flush);
```

## Function, Example 2: Propagate Trace Context to HTTP

```php
<?php
$span = king_telemetry_start_span('nav.submit', ['invoice_id' => 'INV-1002']);

$headers = king_telemetry_inject_context([
    'content-type' => 'application/json',
    'accept' => 'application/json',
]);

$response = king_client_send_request(
    'http://127.0.0.1:8080/nav/submit',
    'POST',
    $headers,
    json_encode(['invoice_id' => 'INV-1002'], JSON_THROW_ON_ERROR),
    ['timeout_ms' => 3000]
);

king_telemetry_record_metric('nav_submit_total', 1, [
    'status' => (string) ($response['status'] ?? 0),
]);

king_telemetry_end_span($span);
king_telemetry_flush();
```

## OO, Example 1: Userland Tracer

```php
<?php
final class Tracer
{
    public function start(string $name, array $attributes = []): string
    {
        return king_telemetry_start_span($name, $attributes);
    }

    public function end(string $spanId, array $attributes = []): void
    {
        king_telemetry_end_span($spanId, $attributes);
    }
}

$tracer = new Tracer();
$span = $tracer->start('invoice.map', ['invoice_id' => 'INV-1003']);
$tracer->end($span, ['result' => 'ok']);
```

## OO, Example 2: Instrumented Service

```php
<?php
final class InstrumentedInvoiceSubmitter
{
    public function __construct(private Tracer $tracer) {}

    public function submit(array $invoice): array
    {
        $span = $this->tracer->start('invoice.submit', [
            'invoice_id' => (string) $invoice['id'],
        ]);

        try {
            king_telemetry_record_metric('invoice_submit_attempt_total', 1);

            $response = king_client_send_request(
                'http://127.0.0.1:8080/invoices',
                'POST',
                ['content-type' => 'application/json'],
                json_encode($invoice, JSON_THROW_ON_ERROR)
            );

            $this->tracer->end($span, ['http.status_code' => $response['status'] ?? 0]);
            return $response;
        } catch (Throwable $e) {
            $this->tracer->end($span, ['error' => $e->getMessage()]);
            throw $e;
        }
    }
}
```

## Native web server metrics

With `king.otel_enable` and `king.otel_metrics_enable` enabled, the server records the following in the existing process-local metric registry. An embedded network loop can retrieve them with `king_telemetry_get_metrics()`. Keep network exporters outside the request scheduling loop.

| Metric name or prefix | Meaning |
| --- | --- |
| `king.server.queue_wait_ms` | Histogram of elapsed monotonic time from a completed request entering the ready queue to its removal for dispatch. |
| `king.server.queue_expired` | Requests dropped upon reaching their queue deadline. |
| `king.server.loop_lag_ms` | Histogram of lateness of a 250 ms network-loop heartbeat. An idle poll is bounded by the heartbeat deadline. |
| `king.server.tls.hybrid_available` | The built server provider can configure X25519MLKEM768. |
| `king.server.tls.<transport>.<policy>.<group>.full` or `.resumption_psk` | Completed handshake count with group reported by the pinned BoringSSL session. Transport is `tcp` or `quic`. |
| `king.server.tls.<transport>.preferred.classical_fallback` | Completed preferred-policy handshakes with a negotiated classical group. |
| `king.server.tls.<transport>.<policy>.certificate_verify.<algorithm>` | Count of outgoing TLS CertificateVerify messages observed on the wire path. A signature can be sent before a handshake fails. Resumption can authenticate with a PSK. |
| `king.server.tls.<transport>.<policy>.handshake_fatal_alert` | Fatal TLS alerts observed during the handshake. Pre-TLS drops, timeouts without an alert and post-handshake disconnects are outside this metric. |

To inspect a live `bin/king-webserver`, set `KING_SERVER_METRICS_SOCKET` to an operator-owned local Unix datagram path in a private directory. Bind a datagram receiver there and send SIGUSR1 to the network process. It sends a best-effort JSON snapshot of the latest values, including cumulative counters, without flushing the registry. A full or absent receiver drops the sample. Histograms use King's aggregate export path for count, range and sum. Metric names contain only server-defined dimensions and provider-defined algorithm names.
