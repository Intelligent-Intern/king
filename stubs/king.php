<?php
declare(strict_types=1);

/**
 * King PHP Extension Stubs
 *
 * IDE/type stubs mirroring the current procedural/resource runtime API.
 * Keep in sync with C arginfo (generated stubs).
 *
 * @api
 */

namespace {
    function king_await(\King\Awaitable $awaitable, ?int $timeout_ms = null): mixed {}
    function king_awaitable_poll(\King\Awaitable $awaitable, int $timeout_ms = 0): bool {}
    function king_awaitable_cancel(\King\Awaitable $awaitable): bool {}
    function king_awaitable_status(\King\Awaitable $awaitable): string {}
    /** @param array<array-key,\King\Awaitable> $awaitables */
    function king_awaitable_any(array $awaitables, ?\King\CancelToken $cancel = null): \King\Awaitable {}
    /** @param array<array-key,\King\Awaitable> $awaitables */
    function king_awaitable_all(array $awaitables, ?\King\CancelToken $cancel = null): \King\Awaitable {}

    /**
     * Establish a local runtime QUIC session handle backed by a real
     * non-blocking UDP socket and return a `King\Session` resource.
     * Accepts either an inline config array or a `King\Config` resource.
     * @param mixed $config
     * @return resource|false
     * @throws \King\NetworkException
     */
    function king_connect(string $host, int $port, mixed $config = null) {}

    /**
     * Close a low-level session handle.
     * The current runtime keeps the resource readable so stats can
     * still report a closed snapshot after shutdown.
     */
    function king_close($session): bool {}

    /**
     * Send a one-shot client request through the active runtime dispatcher.
     * The current build routes real traffic only onto the active HTTP/1
     * runtime for absolute `http://` URLs and returns a normalized response
     * snapshot with `status`, `status_line`, `headers`, `body`, `protocol`,
     * `transport_backend`, and `effective_url`; chunked responses are
     * decoded, redirects can be followed via `follow_redirects` plus
     * `max_redirects`, and self-delimited same-origin HTTP/1.1 responses
     * may reuse a request-scoped keep-alive socket. With
     * `options['response_stream'] => true`, the live HTTP/1 path instead
     * returns a single-use `King\HttpRequestContext` resource for
     * self-delimited responses; redirect following still resolves onto the
     * final HTTP/1 response context, and this mode remains unavailable on
     * HTTP/2 and HTTP/3.
     * Validation failures return `false`; unsupported protocol/TLS/runtime
     * states throw specialized King exceptions.
     * @param array<string,mixed>|null $headers
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|resource|false
     * @throws \King\ProtocolException
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     */
    function king_send_request(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): mixed {}

    function king_send_request_async(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): \King\Awaitable {}

    /**
     * Legacy receive half of the historical request/response split.
     * Consumes a live single-use `King\HttpRequestContext` resource produced
     * by the HTTP/1 `response_stream` slice and materializes a `King\Response`.
     * The active slice covers bodyless, `Content-Length`-delimited, and
     * `chunked` HTTP/1 responses.
     */
    function king_receive_response(mixed $request_context): \King\Response {}

    /**
     * Parse a user-provided HTTP 103-style header array against a live
     * `King\HttpRequestContext` and append any `Link` hints to the pending
     * hint list stored on that request context.
     * This is a request-context API surface; the active HTTP/1 runtime does
     * not yet auto-harvest on-wire interim `103` responses on its own.
     * @param mixed $request_context
     * @param array<string,mixed> $headers
     */
    function king_client_early_hints_process(mixed $request_context, array $headers): bool {}

    /**
     * Return the currently stored pending Early Hints for a live
     * `King\HttpRequestContext`.
     * Each parsed hint is exposed as an associative array with `url` plus any
     * parsed `Link` parameters such as `rel`, `as`, or `crossorigin`.
     * @param mixed $request_context
     * @return array<int,array<string,mixed>>
     */
    function king_client_early_hints_get_pending(mixed $request_context): array {}

    /**
     * Client-facing alias for `king_send_request()` with the same active
     * HTTP/1 dispatcher semantics, including chunked decoding, optional
     * redirect following via `follow_redirects` plus `max_redirects`, and
     * request-scoped same-origin keep-alive reuse for self-delimited
     * HTTP/1.1 responses. With `options['response_stream'] => true`, the
     * live HTTP/1 path instead returns a single-use
     * `King\HttpRequestContext` resource
     * for self-delimited responses; redirect following still resolves onto
     * the final HTTP/1 response context, and this mode remains unavailable
     * on HTTP/2 and HTTP/3.
     * @param array<string,mixed>|null $headers
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|resource|false
     * @throws \King\ProtocolException
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     */
    function king_client_send_request(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): mixed {}

    function king_client_send_request_async(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): \King\Awaitable {}

    /**
     * Direct live HTTP/1 one-shot request path over a native TCP socket.
     * Only absolute `http://` URLs are live in the current runtime;
     * chunked responses are decoded, redirects can be followed via
     * `follow_redirects` plus `max_redirects`, and self-delimited
     * same-origin HTTP/1.1 responses may reuse a request-scoped
     * keep-alive socket. With `options['response_stream'] => true`, the
     * live HTTP/1 path instead returns a single-use
     * `King\HttpRequestContext` resource
     * for self-delimited responses; redirect following still resolves onto
     * the final HTTP/1 response context.
     * @param array<string,mixed>|null $headers
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|resource|false
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     * @throws \King\ProtocolException
     */
    function king_http1_request_send(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): mixed {}

    function king_http1_request_send_async(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): \King\Awaitable {}

    /**
     * Direct live HTTP/2 one-shot request path over the active libcurl runtime.
     * Supports absolute `http://` h2c and `https://` ALPN-backed URLs, keeps a
     * TLS-sensitive per-origin session pool alive for reuse, and returns a
     * normalized response array with lifecycle metadata like
     * `response_complete`, `body_bytes`, `header_bytes`, and `stream_kind`.
     * With `options['capture_push'] => true`, nested pushed responses are
     * attached under `pushes`.
     * @param array<string,mixed>|null $headers
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|false
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     * @throws \King\ProtocolException
     */
    function king_http2_request_send(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): array|false {}

    function king_http2_request_send_async(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): \King\Awaitable {}

    /**
     * Direct live HTTP/2 multiplex leaf over the active libcurl session pool.
     * Each request entry accepts `url`, optional `method`, optional `headers`,
     * and optional `body`. The current leaf requires every entry to target the
     * same absolute `http://` or `https://` origin plus TLS profile so it can
     * share one HTTP/2 session honestly; responses are returned in input order.
     * With `options['capture_push'] => true`, pushed responses are attached to
     * the originating request under `pushes`.
     * @param array<int,array<string,mixed>> $requests
     * @param array<string,mixed>|null $options
     * @return array<int,array<string,mixed>>|false
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     * @throws \King\ProtocolException
     */
    function king_http2_request_send_multi(array $requests, ?array $options = null): array|false {}

    function king_http2_request_send_multi_async(array $requests, ?array $options = null): \King\Awaitable {}

    /**
     * Direct live HTTP/3 one-shot request path over the active QUIC runtime.
     * Supports absolute `https://` URLs and returns the normalized response
     * snapshot used across the active client leaves, including HTTP/3 ticket
     * metadata such as `tls_has_session_ticket`, `tls_session_ticket_length`,
     * `tls_ticket_source`, `tls_session_resumed`, and whether the request was
     * sent while the runtime was still in the early-data phase via
     * `tls_request_sent_in_early_data`, plus QUIC transport counters such as
     * `quic_packets_lost`, `quic_packets_retransmitted`, and
     * `quic_lost_bytes`.
     * @param array<string,mixed>|null $headers
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|false
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     * @throws \King\ProtocolException
     */
    function king_http3_request_send(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): array|false {}

    function king_http3_request_send_async(string $url, ?string $method = 'GET', ?array $headers = null, mixed $body = null, ?array $options = null): \King\Awaitable {}

    /**
     * Direct live HTTP/3 multiplex leaf over one active QUIC + HTTP/3
     * connection. Each request entry accepts `url`, optional `method`,
     * optional `headers`, and optional `body`. The current leaf requires every
     * entry to target the same absolute `https://` origin plus TLS profile so
     * it can share one HTTP/3 session honestly; responses are returned in
     * input order with the same transport and ticket metadata shape as the
     * one-shot HTTP/3 leaf.
     * @param array<int,array<string,mixed>> $requests
     * @param array<string,mixed>|null $options
     * @return array<int,array<string,mixed>>|false
     * @throws \King\NetworkException
     * @throws \King\TimeoutException
     * @throws \King\TlsException
     * @throws \King\ProtocolException
     */
    function king_http3_request_send_multi(array $requests, ?array $options = null): array|false {}

    function king_http3_request_send_multi_async(array $requests, ?array $options = null): \King\Awaitable {}

    /**
     * Materialize an on-wire validated WebSocket client connection resource.
     * The current runtime accepts absolute `ws://` and `wss://` URLs,
     * performs a real client handshake, snapshots optional handshake headers
     * plus `connection_config`, `max_payload_size`, `ping_interval_ms`, and
     * `handshake_timeout_ms`, and returns a `King\WebSocket` resource.
     * @param array<string,mixed>|null $headers
     * @param array<string,mixed>|null $options
     * @return resource|false
     */
    function king_client_websocket_connect(string $url, ?array $headers = null, ?array $options = null) {}

    function king_client_websocket_connect_async(string $url, ?array $headers = null, ?array $options = null): \King\Awaitable {}

    /**
     * Send a WebSocket text or binary frame on an active `King\WebSocket`
     * resource.
     * Client-created resources use a live socket; server-upgrade resources
     * still use the local server-side runtime slice in v1.
     * @param mixed $websocket
     */
    function king_client_websocket_send(mixed $websocket, string $data, bool $is_binary = false): bool {}

    function king_client_websocket_send_async(mixed $websocket, string $data, bool $is_binary = false): \King\Awaitable {}

    /**
     * Receive the next available frame payload from an active
     * `King\WebSocket` resource. Returns `""` when no payload is currently
     * queued and the connection remains open.
     * @param mixed $websocket
     * @return string|false
     */
    function king_client_websocket_receive(mixed $websocket, int $timeout_ms = -1): string|false {}

    function king_client_websocket_receive_async(mixed $websocket, int $timeout_ms = -1): \King\Awaitable {}

    /**
     * Send a WebSocket ping on an active `King\WebSocket` resource.
     * @param mixed $websocket
     */
    function king_client_websocket_ping(mixed $websocket, string $payload = ""): bool {}

    /**
     * Return the current numeric connection state for an active
     * `King\WebSocket` resource.
     * @param mixed $websocket
     */
    function king_client_websocket_get_status(mixed $websocket): int {}

    /**
     * Close the active `King\WebSocket` resource with optional close metadata.
     * Client-created resources send a real close frame and keep already
     * received payloads drainable until empty.
     * @param mixed $websocket
     */
    function king_client_websocket_close(mixed $websocket, int $status_code = 1000, string $reason = ""): bool {}

    /**
     * Alias for `king_client_websocket_send()` over the same runtime.
     * @param mixed $websocket
     */
    function king_websocket_send(mixed $websocket, string $data, bool $is_binary = false): bool {}

    /**
     * Bind an RTP socket on a local address.
     * @return resource|false
     */
    function king_rtp_bind(string $host, int $port) {}

    /**
     * Get ICE credentials (ufrag and password) for an RTP socket.
     * @return array{ufrag:string,pwd:string}|false
     */
    function king_rtp_ice_credentials($socket) {}

    /**
     * Get the DTLS fingerprint for an RTP socket.
     * @return string|false
     */
    function king_rtp_dtls_fingerprint($socket) {}

    /**
     * Perform DTLS handshake with a remote peer.
     * @return bool|false
     */
    function king_rtp_dtls_accept($socket, string $ip, int $port, int $timeout_ms = 5000) {}

    /**
     * Receive RTP data from a peer.
     * @return array|false
     */
    function king_rtp_recv($socket, int $timeout_ms = 0) {}

    /**
     * Send RTP data to a peer.
     * @return bool|false
     */
    function king_rtp_send($socket, string $host, int $port, string $data) {}

    /**
     * Close an RTP socket.
     */
    function king_rtp_close($socket) {}

    /**
     * Create an MCP connection-state resource for the active runtime.
     * This stores host, port, optional `King\Config`, and the explicit
     * open/closed lifecycle for the active remote peer socket.
     * `options['default_timeout_ms']` sets the per-connection timeout default
     * for later request, IIBIN, upload, and download operations. `timeout_ms`
     * is accepted as an alias at connection creation time. Per-call
     * `timeout_ms` overrides this default.
     * @param mixed $config
     * @param array<string,mixed>|null $options
     * @return resource|false
     */
    function king_mcp_connect(string $host, int $port, mixed $config, ?array $options = null) {}

    /**
     * Validate the active MCP connection state and request shape, then
     * exchange a unary request with the configured remote peer and return the
     * normalized response payload.
     * @param mixed $connection
     * `options` may include `timeout_ms`, `deadline_ms` (monotonic deadline
     * in milliseconds), and `cancel`.
     * @param array<string,mixed>|null $options
     * @return string|false
     */
    function king_mcp_request(mixed $connection, string $service_name, string $method_name, string $request_payload, ?array $options = null): string|false {}

    function king_mcp_request_async(mixed $connection, string $service_name, string $method_name, string $request_payload, ?array $options = null): \King\Awaitable {}

    /**
     * Encode request data with the `request_schema` configured under
     * `mcp.iibin_routes` for this connection's `(service, method)` route,
     * exchange it over King's internal line-framed MCP peer transport, and
     * decode the response when that route defines `response_schema`.
     *
     * Schemas are fixed by the `King\Config` snapshot used at connect time;
     * they cannot be overridden per request.
     *
     * @param mixed $connection
     * @param mixed $data
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|object|string|false
     */
    function king_mcp_request_iibin(mixed $connection, string $service_name, string $method_name, mixed $data, ?array $options = null): array|object|string|false {}

    function king_mcp_request_iibin_async(mixed $connection, string $service_name, string $method_name, mixed $data, ?array $options = null): \King\Awaitable {}

    /**
     * Normalize a public MCP server definition for JSON-RPC stdio and
     * Streamable HTTP transports. Creation options are applied once to the
     * normalized definition; supported keys are `streamable_http.prefer_sse`
     * and `streamable_http.allowed_origins`, with top-level shortcuts
     * `prefer_sse` and `allowed_origins`.
     *
     * @param array<string,mixed> $definition
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>|false
     */
    function king_mcp_server_create(array $definition, ?array $options = null): array|false {}

    /**
     * Handle one public MCP JSON-RPC message. Requests return a JSON-encoded
     * JSON-RPC response; notifications return null.
     *
     * @param array<string,mixed> $server
     * @param string|array<string,mixed> $message
     * @param array<string,mixed>|null $context
     */
    function king_mcp_server_handle_jsonrpc(array $server, mixed $message, ?array $context = null): ?string {}

    /**
     * Adapt a King HTTP request array to the MCP Streamable HTTP transport.
     *
     * @param array<string,mixed> $server
     * @param array<string,mixed> $request
     * @param array<string,mixed>|null $context
     * @return array{status:int,headers:array<string,string>,body:string}
     */
    function king_mcp_server_handle_http(array $server, array $request, ?array $context = null): array {}

    /**
     * Run the public MCP stdio transport until EOF.
     *
     * @param array<string,mixed> $server
     * @param array<string,mixed>|null $options
     */
    function king_mcp_server_stdio(array $server, ?array $options = null): bool {}

    /**
     * Drain a PHP stream and upload the bytes to the active remote MCP peer
     * under the `(service, method, stream_identifier)` tuple. The tuple is
     * encoded internally so binary-safe identifiers stay collision-free.
     * `options` may include `timeout_ms`, `deadline_ms` (monotonic deadline
     * in milliseconds), and `cancel`.
     * @param mixed $connection
     * @param resource $stream
     */
    function king_mcp_upload_from_stream(mixed $connection, string $service_name, string $method_name, string $stream_identifier, $stream, ?array $options = null): bool {}

    /**
     * Resolve a previously uploaded remote MCP transfer by treating
     * `$request_payload` as the opaque collision-free transfer identifier,
     * then stream the fetched bytes into the destination stream.
     * `options` may include `timeout_ms`, `deadline_ms` (monotonic deadline
     * in milliseconds), and `cancel`.
     * @param mixed $connection
     * @param resource $stream
     */
    function king_mcp_download_to_stream(mixed $connection, string $service_name, string $method_name, string $request_payload, $stream, ?array $options = null): bool {}

    /**
     * Close an MCP connection-state resource and the active remote peer
     * socket. The resource remains readable for stable post-close validation.
     * @param mixed $connection
     */
    function king_mcp_close(mixed $connection): bool {}

    /**
     * Drive events on a low-level session handle.
     * In the current runtime this waits on the active UDP socket via
     * `poll(2)`, updates transport counters, may emit a controlled probe
     * datagram when the configured QUIC ping interval is forced to `0`, and
     * drains received datagrams into the local session snapshot.
     * Validation failures still return `false`; native socket failures throw.
     * @throws \King\NetworkException
     */
    function king_poll($session, int $timeout_ms = 0): bool {}

    /**
     * Record a local stream-cancel intent on a `King\Session` resource.
     * The current runtime does not have a live transport backend yet,
     * but it stores cancel state, rejects duplicate stream IDs per session,
     * and exposes the result via `king_get_stats()`.
     * @param mixed $session
     */
    function king_cancel_stream(int $stream_id, string $how = 'both', mixed $session = null): bool {}

    /**
     * Client-facing alias for `king_cancel_stream()` with the same local
     * runtime semantics.
     * @param mixed $session
     */
    function king_client_stream_cancel(int $stream_id, string $how = 'both', mixed $session = null): bool {}

    /**
     * Validate and store the default CA file path for the active local
     * runtime TLS runtime.
     */
    function king_set_ca_file(string $path): bool {}

    /**
     * Client-facing alias for `king_set_ca_file()`.
     */
    function king_client_tls_set_ca_file(string $path): bool {}

    /**
     * Validate and store the default client certificate and key paths for the
     * active local runtime TLS runtime.
     */
    function king_set_client_cert(string $cert, string $key): bool {}

    /**
     * Client-facing alias for `king_set_client_cert()`.
     */
    function king_client_tls_set_client_cert(string $cert, string $key): bool {}

    /**
     * Export the current session-local ticket blob from the active client
     * runtime.
     * @param mixed $session
     */
    function king_export_session_ticket(mixed $session): string {}

    /**
     * Client-facing alias for `king_export_session_ticket()`.
     * @param mixed $session
     */
    function king_client_tls_export_session_ticket(mixed $session): string {}

    /**
     * Import a session ticket into the active client runtime and
     * publish it into the shared ticket ring.
     * @param mixed $session
     */
    function king_import_session_ticket(mixed $session, string $ticket): bool {}

    /**
     * Client-facing alias for `king_import_session_ticket()`.
     * @param mixed $session
     */
    function king_client_tls_import_session_ticket(mixed $session, string $ticket): bool {}

    /**
     * Active local HTTP/1 single-dispatch server leaf.
     * Validates host, port, config, and callback, materializes one local
     * `King\Session` snapshot, invokes the handler once with a normalized
     * HTTP/1-style request array, validates the returned response array, and
     * then closes the local session snapshot.
     * @param mixed $config
     */
    function king_http1_server_listen(string $host, int $port, mixed $config, callable $handler): bool {}

    /**
     * Active one-shot on-wire HTTP/1 listener leaf.
     * Binds a real TCP socket, accepts exactly one request, materializes one
     * `King\Session` snapshot over the accepted socket, invokes the handler,
     * writes one HTTP/1 response when no websocket upgrade takes ownership,
     * and then closes the listener/session. The listener keeps exclusive bind
     * semantics and does not opt into same-UID TCP port sharing. This is the
     * narrow v1 wire leaf for real server-side websocket upgrade verification.
     * @param mixed $config
     */
    function king_http1_server_listen_once(string $host, int $port, mixed $config, callable $handler): bool {}

    /**
     * Active local HTTP/2 single-dispatch server leaf over the same
     * `King\Session` runtime.
     * The handler receives a normalized HTTP/2-style request array with
     * pseudo-header-style metadata and the same local session snapshot
     * contract as the HTTP/1 leaf.
     * @param mixed $config
     */
    function king_http2_server_listen(string $host, int $port, mixed $config, callable $handler): bool {}

    /**
     * Active one-shot on-wire HTTP/2 listener leaf.
     * Binds a real TCP socket, accepts exactly one h2c connection, reads one
     * request stream, materializes one `King\Session` snapshot over the
     * accepted socket, invokes the handler once with a normalized HTTP/2-style
     * request array, writes one HTTP/2 response, sends a clean GOAWAY, and
     * then closes the listener/session.
     * @param mixed $config
     */
    function king_http2_server_listen_once(string $host, int $port, mixed $config, callable $handler): bool {}

    /**
     * Active local HTTP/3 single-dispatch server leaf over the same
     * `King\Session` runtime.
     * The handler receives a normalized HTTP/3-style request array with
     * pseudo-header-style metadata plus local `h3` ALPN/transport snapshot
     * fields; a real QUIC listener/accept/streaming backend remains outside
     * this leaf.
     * @param mixed $config
     */
    function king_http3_server_listen(string $host, int $port, mixed $config, callable $handler): bool {}

    /** Open an exclusive UDP listener. Returns a resource, or false on startup failure. */
    function king_http3_server_reload_tcp_tls(mixed $listener, mixed $config, array $tcpHosts = []): bool {}
    function king_http3_server_open(string $host, int $port, mixed $config, ?string $serverName = null, array $tcpHosts = [], ?string $tcpBodyDirectory = null, bool $tcpOnly = false): mixed {}
    function king_http3_server_start_workers(mixed $listener, string $bootstrap, ?int $count = null): bool {}
    function king_http3_server_worker(string $bootstrap): bool {}
    function king_http3_server_poll(mixed $listener, ?callable $handler = null, int $timeout_ms = 1000): bool {}
    function king_http3_server_close(mixed $listener): void {}

    /**
     * Active one-shot on-wire HTTP/3 listener leaf.
     * Binds a real UDP socket, accepts exactly one QUIC connection, drives one
     * HTTP/3 request stream over the active LSQUIC runtime, materializes one
     * `King\Session` snapshot over the accepted socket, invokes the handler
     * once with a normalized HTTP/3-style request array, writes one HTTP/3
     * response, sends a clean `GOAWAY`, and then closes the listener/session.
     * @param mixed $config
     */
    function king_http3_server_listen_once(string $host, int $port, mixed $config, callable $handler): bool {}

    /**
     * Active local server-index dispatcher.
     * Resolves `null`, inline config arrays, and `King\Config` handles,
     * chooses HTTP/3 when TCP is disabled, otherwise HTTP/2 when
     * `http2.enable` is active, otherwise HTTP/1, and forwards to the
     * selected listener leaf. In the current runtime, HTTP/1, HTTP/2,
     * and HTTP/3 are active local single-dispatch leaves.
     * @param mixed $config
     */
    function king_server_listen(string $host, int $port, mixed $config, callable $handler): bool {}

    /**
     * Register a local server-side cancel callback for one stream on an open
     * `King\Session` resource or object.
     * The handler is stored on the shared session snapshot and invoked once
     * when the same local stream is later cancelled via `king_cancel_stream()`.
     * @param mixed $session
     */
    function king_server_on_cancel(mixed $session, int $stream_id, callable $handler): bool {}

    /**
     * Validate and normalize one server-side Early Hints batch for one
     * stream on an open `King\Session` resource or object.
     * The current runtime stores the normalized header pairs on the
     * session snapshot, exposes the last batch plus counters via
     * `king_get_stats()`, and emits a real `103 Early Hints` block on the
     * HTTP/1 one-shot listener before the final response for the same stream.
     * @param mixed $session
     * @param array<int|string,mixed> $hints
     */
    function king_server_send_early_hints(mixed $session, int $stream_id, array $hints): bool {}

    /**
     * Materialize a server-side `King\WebSocket` resource for one stream on
     * an open `King\Session` resource or object.
     * Local HTTP/1/2/3 listener leaves produce an in-process bidirectional
     * frame resource backed by the shared bounded queue/runtime slice. The
     * on-wire `king_http1_server_listen_once()` leaf upgrades a real HTTP/1
     * websocket request, attaches socket-backed frame I/O, and keeps the
     * resource handler-owned for the callback lifetime.
     * @param mixed $session
     * @return resource|false
     */
    function king_server_upgrade_to_websocket(mixed $session, int $stream_id) {}

    /**
     * Validate and apply a local server-side TLS reload snapshot on an open
     * `King\Session` resource or object.
     * The current runtime requires readable replacement certificate
     * and key paths, also requires the configured `tls_ticket_key_file` to
     * be readable when set, stores the last local server-TLS snapshot
     * plus apply/reload counters on the shared session stats, and keeps that
     * contract valid during active on-wire request handling.
     * @param mixed $session
     */
    function king_server_reload_tls_config(mixed $session, string $cert_file_path, string $key_file_path): bool {}

    /**
     * Initialize the local server-side telemetry snapshot on an open
     * `King\Session` resource or object.
     * Accepts `null`, inline config arrays, and `King\Config` handles.
     * @param mixed $session
     * @param mixed $config
     */
    function king_server_init_telemetry(mixed $session, mixed $config): bool {}

    /**
     * Return the normalized peer-certificate subject snapshot for a live
     * server-capable session when the provided capability matches.
     * @param mixed $session
     * @return array<string,mixed>|false
     */
    function king_session_get_peer_cert_subject(mixed $session, int $capability): array|false {}

    /**
     * Mark a live server-capable session as closed by the server side when
     * the provided capability matches the active session snapshot.
     * @param mixed $session
     */
    function king_session_close_server_initiated(mixed $session, int $capability, int $error_code = 0, string $reason = ''): bool {}

    /**
     * Validate and materialize a local admin-listener snapshot for an open
     * server `King\Session` resource or object.
     * The current runtime resolves `null`, inline config arrays, and
     * `King\Config` handles, requires explicit enablement plus readable
     * `mtls` material, and stores the last bind/auth snapshot plus reload
     * counters on the shared session stats.
     * @param mixed $target_server
     * @param mixed $config
     */
    function king_admin_api_listen(mixed $target_server, mixed $config): bool {}

    /**
     * Extension version string.
     */
    function king_version(): string {}

    /**
     * Create a King\Config resource from optional overrides.
     * The canonical runtime-build override surface uses namespaced keys
     * under `quic.`, `tls.`, `http2.`, `tcp.`, `autoscale.`, `mcp.`,
     * `orchestrator.`, `geometry.`, `smartcontract.`, `ssh.`,
     * `storage.`, `cdn.`, `dns.`, and `otel.`. The CDN method override
     * accepts standard HTTP methods including RFC 10008 `QUERY`.
     * @param array<string,mixed>|null $options
     * @return resource|false
     * @throws \King\RuntimeException
     */
    function king_new_config(?array $options = null) {}

    /**
     * Build and extension health information for the active module.
     * @return array{
     *   status:string,
     *   build:string,
     *   version:string,
     *   php_version:string,
     *   pid:int,
     *   config_override_allowed:bool,
     *   active_runtime_count:int,
     *   active_runtimes:list<string>,
     *   stubbed_api_group_count:int,
     *   stubbed_api_groups:list<string>
     * }
     */
    function king_health(): array {}

    /**
     * Last error message from the shared runtime error buffer
     * (prefer exceptions).
     */
    function king_get_last_error(): string {}

    /**
     * Compatibility alias for the shared runtime error buffer used by the
     * active local WebSocket runtime.
     */
    function king_client_websocket_get_last_error(): string {}

    /** Compatibility alias for the shared error buffer used by the MCP runtime. */
    function king_mcp_get_error(): string {}

    /**
     * Transport stats for a low-level handle.
     * The current runtime returns a stable local snapshot with
     * `build`, `transport`, `host`, `port`, `state`, `connected_at`,
     * `last_activity_at`, `poll_calls`, `last_poll_timeout_ms`,
     * `cancel_calls`, `canceled_stream_count`, `last_canceled_stream_id`,
     * `last_cancel_mode`, TLS defaults such as `tls_default_ca_file`,
     * `tls_default_cert_file`, `tls_default_key_file`,
     * `tls_ticket_key_file`, and ticket state such as
     * `tls_enable_early_data`, `tls_session_ticket_lifetime_sec`,
     * `tls_has_session_ticket`, `tls_session_ticket_length`,
     * `tls_ticket_source`, transport fields such as `transport_backend`,
     * `transport_state`, `transport_has_socket`, `transport_socket_family`,
     * `transport_local_address`, `transport_local_port`,
     * `transport_peer_address`, `transport_peer_port`,
     * `transport_connect_timeout_ms`, `transport_ping_interval_ms`,
     * `transport_datagrams_enable`, `transport_last_poll_result`,
     * `transport_last_errno`, `transport_error_scope`,
     * `transport_rx_datagram_count`, `transport_rx_bytes`,
     * `transport_tx_datagram_count`, `transport_tx_bytes`,
     * config binding fields for the currently attached runtime config,
     * and `config_option_count`.
     * @return array<string,mixed>|false
     */
    function king_get_stats($session): array|false {}

    /**
     * Run one userland writer callback behind a host-local exclusive lock and
     * return the callback result. Supported options include `lock_path`,
     * `timeout_ms`, and `poll_us`.
     * @param callable():mixed $writer
     * @param array<string,mixed>|null $options
     * @return mixed
     * @throws \King\RuntimeException|\King\TimeoutException|\ValueError
     */
    function king_db_ingest(string $name, callable $writer, ?array $options = null): mixed {}

    /**
     * Initializes local runtime settings for the object-store/CDN
     * layer without replacing the extension-wide INI configuration.
     * The verified v1 storage contract is `local_fs`, `distributed`,
     * `cloud_s3`, `cloud_gcs`, and `cloud_azure` payload storage with local
     * `.meta` sidecars.
     * `memory_cache` is accepted as a compatibility alias that resolves
     * to the same local filesystem backend. The `distributed` backend now
     * stores committed payloads under `storage_root_path/.king-distributed/`
     * and also persists a private coordinator-state file under
     * `storage_root_path/.king-distributed/coordinator.state`, exposing that
     * runtime recovery/status surface through `king_object_store_get_stats()`.
     * Supported keys are
     * `primary_backend`, `backup_backend`, `storage_root_path`,
     * `max_storage_size_bytes`, `replication_factor`, `chunk_size_kb`,
     * `cloud_credentials`, and `cdn_config` with `enabled`,
     * `cache_size_mb`, `default_ttl_seconds`, optional
     * `origin_http_endpoint`, and optional `origin_request_timeout_ms`.
     * A configured `cdn_config.origin_http_endpoint` adds one bounded
     * full-read HTTP origin fallback attempt for `king_object_store_get()`
     * and `king_object_store_get_to_stream()` when the primary backend
     * misses or fails; there is no hidden automatic retry loop. If a
     * previous successful full read already retained a stale `smart_cdn`
     * body, that retained body may still satisfy the same read after an
     * origin timeout or other origin failure. `cloud_credentials`
     * currently accepts `api_endpoint` or `endpoint`, `bucket`,
     * provider-specific auth material such as `access_key` plus
     * `secret_key` for `cloud_s3`, `access_token` for `cloud_gcs`, or
     * `access_token` plus `container` for `cloud_azure`, plus optional
     * `region`, `session_token`, `path_style`, `account_name`, and
     * `verify_tls`.
     * `max_storage_size_bytes` is now the shared runtime quota on committed
     * primary-inventory bytes across `local_fs` and the real cloud backends.
     * It is not multiplied by replication/backups and it is not a claim about
     * provider-native bucket/account quotas.
     * @param array<string,mixed> $config
     * @throws \King\ValidationException
     */
    function king_object_store_init(array $config): bool {}

    /**
     * Stores one fully materialized object payload in the current runtime
     * object-store registry. Supported write options today are
     * `content_type`, `content_encoding`, `expires_at`, `cache_ttl_sec`,
     * `object_type`, `cache_policy`, `integrity_sha256`, `if_match`,
     * `if_none_match`, and `expected_version`.
     * `if_match`/`if_none_match` follow the stored strong-validator/ETag
     * contract in the spirit of RFC 7232, while `expected_version`
     * provides the matching object-store-native version precondition.
     * Object mutation is exclusive per object id: conflicting writes,
     * deletes, or active resumable upload sessions on the same object fail
     * with `King\RuntimeException` instead of racing hidden last-writer-wins
     * behavior into the runtime.
     * For bounded-memory ingress, use `king_object_store_put_from_stream()`.
     * For explicit provider-native cloud upload sessions, use
     * `king_object_store_begin_resumable_upload()` and its append/complete
     * companions.
     * @param array<string,mixed>|null $options
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_put(string $object_id, string $data, ?array $options = null): bool {}

    /**
     * Stores one object payload from a readable stream using bounded-memory
     * staging and the same metadata/precondition contract as
     * `king_object_store_put()`. Supported write options today are
     * `content_type`, `content_encoding`, `expires_at`, `cache_ttl_sec`,
     * `object_type`, `cache_policy`, `integrity_sha256`, `if_match`,
     * `if_none_match`, and `expected_version`.
     * This surface provides bounded-memory ingress for large objects. For
     * explicit provider-native cloud upload sessions, use
     * `king_object_store_begin_resumable_upload()` and its append/complete
     * companions.
     * Like `king_object_store_put()`, this is an exclusive per-object
     * mutation surface.
     * @param array<string,mixed>|null $options
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_put_from_stream(string $object_id, mixed $stream, ?array $options = null): bool {}

    /**
     * Starts a provider-native cloud upload session for the active primary
     * object-store backend. The public contract is one resumable upload
     * session shape that maps to S3 multipart upload, GCS resumable upload,
     * and Azure Block Blob block-list staging internally.
     * The returned session snapshot now also exposes the active
     * `chunk_size_bytes` contract for sequential appends. Each appended chunk
     * must be non-empty and no larger than that value; the final chunk may be
     * shorter. The session holds the object's mutation lock until completion
     * or abort, so conflicting writes/deletes fail instead of racing the
     * active upload.
     * Supported begin options today are the same metadata/precondition
     * options as `king_object_store_put()`: `content_type`,
     * `content_encoding`, `expires_at`, `cache_ttl_sec`, `object_type`,
     * `cache_policy`, `integrity_sha256`, `if_match`, `if_none_match`, and
     * `expected_version`.
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_begin_resumable_upload(string $object_id, ?array $options = null): array {}

    /**
     * Appends one sequential chunk to an active provider-native cloud upload
     * session. Supported options today are `final` to mark the last chunk.
     * Each appended chunk must contain at least one byte and no more than the
     * session's exported `chunk_size_bytes`; `final=true` only marks the tail
     * chunk and does not widen that limit. Chunks that would push the
     * committed object past `max_storage_size_bytes` are rejected with
     * `King\ValidationException`.
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_append_resumable_upload_chunk(string $upload_id, mixed $stream, ?array $options = null): array {}

    /**
     * Completes an active provider-native cloud upload session and returns the
     * final session snapshot that was committed into the object-store.
     * Upload sessions now survive `king_object_store_init()` re-entry and
     * process/request restart against the same `storage_root_path`; resumed
     * sessions surface `recovered_after_restart=true` in their status
     * snapshots until they are completed or aborted.
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_complete_resumable_upload(string $upload_id): array {}

    /**
     * Aborts an active provider-native cloud upload session. Restart-recovered
     * sessions may also be aborted through the same `upload_id`, and abort
     * releases the per-object mutation lock for a replacement session.
     * @throws \King\RuntimeException|\King\SystemException
     */
    function king_object_store_abort_resumable_upload(string $upload_id): bool {}

    /**
     * Returns the current provider-native cloud upload session snapshot, or
     * `false` when the session does not exist anymore. The stable snapshot now
     * includes `chunk_size_bytes`, `sequential_chunks_required`, and
     * `final_chunk_may_be_shorter`, plus `recovered_after_restart` for
     * sessions rehydrated from persisted upload state.
     * @return array<string,mixed>|false
     */
    function king_object_store_get_resumable_upload_status(string $upload_id): array|false {}

    /**
     * Stable object-store inventory snapshot for the current runtime.
     * @return list<array<string,mixed>>
     * @throws \King\RuntimeException|\King\SystemException
     */
    function king_object_store_list(): array {}

    /**
     * Object-store lookup for the current runtime.
     * Returns the stored payload as one materialized string for local registry
     * hits and `false` on miss. Supported read options today are `offset`
     * and `length`, using byte-range semantics aligned with RFC 7233.
     * Full-object reads validate stored `integrity_sha256` metadata when
     * present and backfill runtime CDN state on a smart_cdn cache miss when
     * the CDN layer is enabled. That same process-local CDN registry now stays
     * inside the active `cdn.cache_memory_limit_mb` budget by evicting older
     * entries when newer full-read warms would otherwise grow it past the
     * configured ceiling, and an oversize full-read body is not allowed to
     * flush smaller already-admitted stale bodies just to fail admission
     * itself. For bounded-memory egress, use
     * `king_object_store_get_to_stream()`.
     * @param array<string,mixed>|null $options
      * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_get(string $object_id, ?array $options = null): string|false {}

    /**
     * Streams one object payload into a writable stream using bounded-memory
     * staged egress. Supported read options today are `offset` and `length`,
     * using byte-range semantics aligned with RFC 7233. Full-object reads
     * validate stored `integrity_sha256` metadata before any payload bytes are
     * written into the destination stream. Reads stay lock-free and observe
     * the last committed local payload/sidecar state.
     * @param array<string,mixed>|null $options
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_get_to_stream(string $object_id, mixed $stream, ?array $options = null): bool {}

    /**
     * Object-store delete for the current runtime.
     * Returns `true` on local registry hits and `false` on miss or when a
     * conflicting per-object mutation is still active.
     * @throws \King\RuntimeException|\King\SystemException
     */
    function king_object_store_delete(string $object_id): bool {}

    /**
     * Exports one object and its `.meta` sidecar to a filesystem directory.
     * The destination directory is created when missing.
     * @return bool
     * @throws \King\RuntimeException|\King\SystemException
     */
    function king_object_store_backup_object(string $object_id, string $destination_path): bool {}

    /**
     * Imports one object (and optional `.meta`) from a filesystem directory.
     * Source path points to the backup export directory containing payload and
     * matching `<object_id>`/`<object_id>.meta` files.
     * This is the public partial-restore surface: it restores exactly one
     * archived object and does not roll through batch snapshot state.
     * @return bool
     * @throws \King\RuntimeException|\King\SystemException
     */
    function king_object_store_restore_object(string $object_id, string $source_path): bool {}

    /**
     * Exports all objects and sidecar metadata from the active object-store.
     * The default mode is a committed full snapshot. Pass
     * `['mode' => 'incremental', 'base_snapshot_path' => '/path/to/base']`
     * to emit a manifest-driven delta backup against an existing committed
     * snapshot.
     * @return bool
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_backup_all_objects(string $path, ?array $options = null): bool {}

    /**
     * Imports all object payload/metadata files from a filesystem backup
     * directory. Restore fails before live mutation if the archive is
     * incomplete, partially corrupted, or manifest-inconsistent. The current
     * batch contract is committed full-snapshot replay or committed
     * incremental-patch replay only; there is no public rolling restore or
     * subset-filter option on this API today.
     * @return bool
     * @throws \King\RuntimeException|\King\SystemException
     */
    function king_object_store_restore_all_objects(string $path): bool {}

    /**
     * Runs a no-op maintenance pass over the local runtime object-store
     * registry and returns a small summary.
     * @return array{
     *   mode:string,
     *   scanned_objects:int,
     *   total_size_bytes:int,
     *   orphaned_entries_removed:int,
     *   bytes_reclaimed:int,
     *   optimized_at:int
     * }
     * @throws \King\RuntimeException
     */
    function king_object_store_optimize(): array {}

    /**
     * Remove expired local object-store entries and return a maintenance
     * summary for the active runtime.
     * `expires_at` is the ordinary-read visibility boundary, while cleanup
     * is the destructive sweep that physically removes already-expired
     * objects.
     * @return array{
     *   mode:string,
     *   scanned_objects:int,
     *   expired_objects_removed:int,
     *   bytes_reclaimed:int,
     *   removal_failures:int,
     *   cleanup_at:int
     * }
     */
    function king_object_store_cleanup_expired_objects(): array {}

    /**
     * Return the stored metadata snapshot for one object-store entry, or
     * `false` when the object is absent. The current snapshot includes
     * payload metadata such as `content_type`, `content_encoding`,
     * `etag`, `integrity_sha256`, `content_length`, `version`,
     * `expires_at`, `object_type`, `object_type_name`, `cache_policy`,
     * `cache_policy_name`, `cache_ttl_seconds`, `is_expired`,
     * backend-presence flags, and HA/distribution state.
     * @return array<string,mixed>|false
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_object_store_get_metadata(string $object_id): array|false {}

    /**
     * Stable schema inventory snapshot for the current runtime.
     * @return list<string>
     */
    function king_proto_get_defined_schemas(): array {}

    /**
     * Registers an enum name for the active runtime.
     * Successful registrations become visible via the proto lookup helpers.
     * @param array<string,int> $enum_values
     * @throws \King\ValidationException|\King\SystemException
     */
    function king_proto_define_enum(string $enum_name, array $enum_values): bool {}

    /**
     * Registers a schema name for the active runtime.
     * The current runtime validates the top-level field shape and stores the
     * declared shape for lookup/introspection plus a minimal primitive and
     * numeric enum encode/decode subset, including floating-point and
     * fixed-width primitives, nested message fields whose child schemas are
     * already runtime-supported, repeated primitive/enum and repeated nested
     * message fields, plus `map<key, scalar|enum|message>` fields whose
     * supported key types are currently `string`, `bool`, and the 32-bit
     * integer variants (`int32`, `uint32`, `sint32`, `fixed32`,
     * `sfixed32`); message values must already be runtime-supported.
     * Runtime-supported scalar/enum/message fields may also opt into
     * `oneof => 'group'`. Packable repeated numeric/enum fields may opt into
     * packed encode with `packed => true`, and packed decode is accepted for
     * those wire-compatible fields, but message fields and maps are never
     * packed and the runtime still does not build a compiled backend.
     * Optional, non-repeated scalar/enum fields may also define `default`,
     * which is applied only during decode when the field is absent from the
     * payload. Map fields use `type => 'map<key,T>'` with the supported key
     * types above. `oneof` fields
     * cannot be repeated, maps, required, or defaulted. Enum values encode
     * from integers or registered member-name strings, while decode still
     * yields numeric enum values.
     * @param array<string,array<string,mixed>> $schema_definition
     * @throws \King\ValidationException|\King\SystemException
     */
    function king_proto_define_schema(string $schema_name, array $schema_definition): bool {}

    /**
     * Stable enum inventory snapshot for the current runtime.
     * @return list<string>
     */
    function king_proto_get_defined_enums(): array {}

    /**
     * Encodes user data using a named IIBIN schema.
     * Unknown schemas throw immediately. The current runtime supports
     * registered zero-field schemas plus a minimal primitive and numeric enum
     * subset, including floating-point and fixed-width primitives, nested
     * message fields whose child schemas are already runtime-supported,
     * repeated primitive/enum and repeated nested message fields,
     * `map<key, scalar|enum|message>` fields over the supported key types,
     * and `oneof` members over the
     * currently runtime-supported scalar/enum/message field shapes. Packable
     * repeated numeric/enum fields encode in unpacked form by default and
     * switch to packed form when the schema field sets `packed => true`;
     * message fields and maps remain unpacked and more complex registered
     * schemas still throw. Decode-time defaults are not auto-encoded;
     * missing optional fields still stay omitted on the wire. Encode rejects
     * payloads that set multiple fields from the same `oneof` group. Enum
     * values accept integers or registered enum member-name strings during
     * encode.
     * @param array<string,mixed>|object $data
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_proto_encode(string $schema_name, mixed $data): string {}

    /**
     * Encodes multiple records with one named IIBIN schema.
     * The result is a list of binary payloads in input iteration order. The
     * whole batch fails on the first invalid record and does not return a
     * partial result. The runtime rejects batches above 65536 records before
     * output allocation and reports the failing batch record index while
     * preserving lower-level encode errors as the previous exception.
     * @param list<array<string,mixed>|object> $records
     * @return list<string>
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_proto_encode_batch(string $schema_name, array $records): array {}

    /**
     * Decodes an IIBIN payload using a named schema.
     * Unknown schemas throw immediately. The current runtime supports
     * registered zero-field schemas plus a minimal primitive and numeric enum
     * subset, including floating-point and fixed-width primitives, nested
     * message fields whose child schemas are already runtime-supported,
     * repeated primitive/enum and repeated nested message fields,
     * `map<key, scalar|enum|message>` fields over the supported key types,
     * and `oneof` members over the
     * currently runtime-supported scalar/enum/message field shapes. The
     * decoder also accepts packed repeated payloads for packable numeric/enum
     * fields; `decode_as_object` may be `true` for recursive `stdClass`,
     * a class-string for top-level hydration, or an
     * `array<string,string>` schema-to-class map for recursive message
     * hydration. Map fields themselves still decode as associative arrays,
     * while message values inside maps follow the same object/class
     * materialization. Target classes must be concrete userland classes
     * without constructors; hydration failures surface as validation errors.
     * When multiple members from the same `oneof` group appear on the wire,
     * the last member wins. Optional, non-repeated scalar/enum fields apply
     * their registered `default` only when absent from the payload. Message
     * fields and maps are never treated as packed, and more complex
     * registered schemas still throw. Enum decode remains numeric even when
     * encode accepted member-name strings.
     * @param bool|string|array<string,string> $decode_as_object
     * @return array<string,mixed>|object
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_proto_decode(string $schema_name, string $binary_data, bool|string|array $decode_as_object = false): array|object {}

    /**
     * Decodes multiple binary IIBIN records with one named schema.
     * The result is a list in input iteration order. The whole batch fails on
     * the first invalid binary record and does not return a partial result.
     * The runtime rejects batches above 65536 records before output allocation,
     * rejects non-string entries before parsing, and reports the failing batch
     * record index while preserving lower-level decode errors as the previous
     * exception.
     * @param list<string> $binary_records
     * @param bool|string|array<string,string> $decode_as_object
     * @return list<array<string,mixed>|object>
     * @throws \King\ValidationException|\King\RuntimeException|\ValueError
     */
    function king_proto_decode_batch(string $schema_name, array $binary_records, bool|string|array $decode_as_object = false): array {}

    /**
     * Checks whether any schema or enum entry is currently registered.
     * Registrations are name-only in the active runtime.
     */
    function king_proto_is_defined(string $name): bool {}

    /**
     * Checks whether a schema is currently registered.
     * Registrations are name-only in the active runtime.
     */
    function king_proto_is_schema_defined(string $schema_name): bool {}

    /**
     * Checks whether an enum is currently registered.
     * Registrations are name-only in the active runtime.
     */
    function king_proto_is_enum_defined(string $enum_name): bool {}

    /**
     * Return SaxonC runtime availability and product metadata for the native
     * XSLT 2.0/3.0 integration.
     * @return array<string,mixed>
     */
    function king_xslt_engine_status(): array {}

    /**
     * Transform one source XML file with one stylesheet and return the
     * materialized result string plus runtime metadata.
     * Supported options are `cwd` and `properties`; unknown options are
     * rejected. Source and stylesheet paths must resolve to readable local
     * files; `cwd` must resolve to a readable and searchable local directory.
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>
     * @throws \King\RuntimeException|\King\ValidationException
     */
    function king_xslt_transform_file(string $source_path, string $stylesheet_path, ?array $options = null): array {}

    /**
     * Transform one source XML file with one stylesheet and write the result
     * to `output_path`.
     * Supported options are `cwd` and `properties`; unknown options are
     * rejected. Source and stylesheet paths must resolve to readable local
     * files; `cwd` must resolve to a readable and searchable local directory.
     * Output is written through a temporary sibling file and moved into place
     * only after SaxonC produced a readable result.
     * @param array<string,mixed>|null $options
     * @return array<string,mixed>
     * @throws \King\RuntimeException|\King\ValidationException
     */
    function king_xslt_transform_to_file(string $source_path, string $stylesheet_path, string $output_path, ?array $options = null): array {}

    /**
     * Resolve the effective King runtime inference model config.
     * The default profile is `auto`: when GPU use is enabled and
     * `inference.gpu_model_artifact` is configured, King selects the
     * `gemma4:12b` profile; otherwise it falls back to `gemma3:1b` through
     * `inference.cpu_model_artifact`. The returned array can be passed to
     * `king_inference_model_load()`.
     * @param mixed $config null, King\Config, or native King\Config resource
     * @return array<string,mixed>
     * @throws \King\ValidationException
     */
    function king_inference_runtime_model_config(mixed $config = null): array {}

    /**
     * Return all effective OpenAI-compatible runtime model registry entries
     * derived from the current King inference config.
     * @param mixed $config null, King\Config, or native King\Config resource
     * @return array<string,mixed>
     * @throws \King\ValidationException
     */
    function king_inference_runtime_model_registry_config(mixed $config = null): array {}

    /**
     * Load the model selected by the effective King runtime inference profile.
     * This is the direct primitive for applications that want "use the
     * configured runtime model" instead of manually composing the model array.
     * @param mixed $config null, King\Config, or native King\Config resource
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_runtime_model_load(mixed $config = null): \King\Inference\Model {}

    /**
     * Return deterministic local mini-op content for OpenAI-style payloads
     * when the runtime can prove the answer without model inference.
     * @param array<string,mixed> $payload
     */
    function king_inference_runtime_mini_op_content(array $payload): ?string {}

    /**
     * Return the effective GPU inference readiness for the current process or
     * a provided King\Config snapshot. This reports configuration, artifact,
     * driver/thermal visibility, the primary refusal reason, all active
     * refusal reasons, and the current decoder-kernel readiness.
     * @param mixed $config null, King\Config, or native King\Config resource
     * @return array<string,mixed>
     * @throws \King\ValidationException
     */
    function king_inference_gpu_runtime_status(mixed $config = null): array {}

    /**
     * Return the effective LLM cache admission status for King inference.
     * The cache is active only for memory-enabled native graph inference. When
     * active, King checks the configured cache path and minimum free disk
     * floor before admitting graph memory cache work. The default cache policy
     * is disabled until the operator opts in through config. Options may
     * override `with_memory` or `with-memory` for a preflight status check.
     * @param mixed $config null, King\Config, or native King\Config resource
     * @param array{with_memory?:bool,with-memory?:bool}|null $options
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_llm_cache_status(mixed $config = null, ?array $options = null): array {}

    /**
     * Register a local quantized GGUF model artifact for King inference.
     * Artifacts are materialized filesystem paths supplied through `artifact`,
     * `artifact.path`, or `artifact_path`; the selected path must be a
     * non-empty string. Backend selection is config-driven.
     * Optional `name`, `quantization`, `owned_by`, `embedding_tensor`, and
     * `token_embedding_tensor` must be non-empty strings when provided;
     * `context_tokens` must be a positive integer when provided.
     * Omitting `backend` selects `king_native_cpu`. The `local` backend
     * streams through the King runner contract; the
     * `king_native_cpu` backend exposes native GGUF metadata, an internal
     * tensor index, native tokenizer lookup, paged KV-cache planning, native
     * graph-backed token streaming, and read-only model mapping without an
     * external inference runtime. The `king_native_gpu` backend may register
     * a GGUF artifact and expose metadata before GPU token generation is ready;
     * its backend capabilities keep streaming and token generation disabled
     * until the decoder kernel exists. Local runner streams preflight the
     * runner executable before fork/exec. GPU use is disabled by default and
     * requires explicit config plus thermal policy when enabled. GPU config is strict:
     * `gpu.enabled` and `gpu.thermal.allow_unmonitored_gpu` must be booleans,
     * `gpu.max_gpu_layers`, `gpu.vram_reserve_mb`, and `gpu.min_free_vram_mb`
     * must be non-negative integers,
     * `gpu.thermal.sensor_path` and `gpu.thermal.sensor_command` must be
     * non-empty strings when provided, and
     * `gpu.thermal.max_temperature_c` must be a positive finite number.
     * `gpu.thermal.check_interval_seconds` must be a non-negative integer.
     * Optional `gpu.power.max_watts` must be a non-negative finite number;
     * values greater than zero require `gpu.power.sensor_command`.
     * `gpu.power.check_interval_seconds` must be a non-negative integer.
     * `gpu.debug.numeric_compare_enabled` and
     * `gpu.debug.numeric_compare_max_values` are internal local diagnostic
     * controls for the CUDA device-vector compare hook; they do not expose a
     * public inference API and are disabled by default.
     * @param array<string,mixed> $config
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_model_load(array $config): \King\Inference\Model {}

    /**
     * Return the normalized metadata for a loaded King inference model,
     * including backend name, configured backend, active backend/device,
     * fallback state, memory mode, backend capabilities, GPU readiness
     * surfaces, explicit GPU decoder and generation readiness, and local
     * runner executable status when the local backend is selected.
     * @return array<string,mixed>
     */
    function king_inference_model_info(\King\Inference\Model $model): array {}

    /**
     * Encode text with the native tokenizer loaded from the model artifact.
     * @return array<string,mixed>
     * @throws \King\RuntimeException
     */
    function king_inference_tokenize(\King\Inference\Model $model, string $text): array {}

    /**
     * Decode one native token id with the tokenizer loaded from the model
     * artifact.
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_token_decode(\King\Inference\Model $model, int $token_id): string {}

    /**
     * Build the complete native CPU token decode graph for one token position.
     * `$token` may be a non-negative token id or the array returned by
     * `king_inference_tokenize()`, in which case `tokens[$position]` feeds the
     * embedding step. The return payload includes a `terminal` descriptor for
     * final norm and output projection wiring.
     * @param int|array{tokens:array<int,int>} $token
     * @param array{emit_token?:bool,emit_logits?:bool,epsilon?:float,rope_base?:float,sampler?:string,temperature?:float,top_k?:int,top_p?:float,seed?:int,state?:array<string,mixed>}|null $options
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_token_decode_graph(\King\Inference\Model $model, int|array $token, int $position, ?array $options = null): array {}

    /**
     * Return a read-only native tensor view descriptor for one tensor from the
     * loaded GGUF artifact. The descriptor includes shape, quantized block
     * format, byte range, bounds status, and native map readiness, but never
     * exposes raw process addresses to PHP.
     * @return array<string,mixed>
     * @throws \King\RuntimeException
     */
    function king_inference_tensor_view(\King\Inference\Model $model, string $name): array {}

    /**
     * Return tensor view descriptors from the loaded GGUF artifact.
     * Options: `prefix` filters tensor names and `limit` limits returned
     * descriptors. Use `limit <= 0` when the complete index is required.
     * @param array{prefix?:string,limit?:int}|null $options
     * @return array<string,mixed>
     */
    function king_inference_tensor_index(\King\Inference\Model $model, ?array $options = null): array {}

    /**
     * Dequantize a bounded element range from one native tensor into PHP
     * floats. Supported tensor formats are scalar F32/F16/BF16/I* types plus
     * Q4_0, Q4_1, Q5_0, Q8_0, Q4_K, Q5_K, and Q6_K block formats.
     * @param array{offset?:int,count?:int,max_values?:int}|null $options
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_tensor_dequantize(\King\Inference\Model $model, string $name, ?array $options = null): array {}

    /**
     * Multiply a rank-1 or rank-2 native tensor by a PHP vector on CPU.
     * Quantized rows use blockwise dot decoding where supported. Rank-2
     * tensors use GGUF order: dimension 0 is columns/input width and dimension
     * 1 is rows/output width. Limits are explicit options so large matrices
     * fail safely instead of accidentally burning the host.
     * @param list<int|float> $input
     * @param array{row_offset?:int,row_limit?:int,max_output_values?:int,max_input_values?:int,max_operations?:int}|null $options
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_tensor_matmul(\King\Inference\Model $model, string $name, array $input, ?array $options = null): array {}

    /**
     * Execute a bounded native tensor mini-graph on a loaded model. Supported
     * ops are `embedding`, `rms_norm`, `linear`, `rope`, `dot`, `scale`, `mul`,
     * `silu`, `slice`, and `add`, plus `stack`, `softmax`, and `weighted_sum` for
     * attention-score and context-vector assembly. `kv_read` and `kv_write` read and update
     * the serializable `state.kv_cache` payload returned by the graph runner;
     * `kv_attention` consumes a strict slot range from that state and returns
     * the scaled QK-softmax context vector for token decoding. `argmax_token`
     * and `sample_token` select the next token from logits; `sample_token`
     * accepts temperature, top-k, top-p, seed, sample_index, and token_offset,
     * then returns `[token_id, probability, logit, rank]`.
     * @param array<string,mixed> $graph
     * @param array{max_vector_values?:int,max_operations?:int,return_outputs?:bool}|null $options
     * @return array<string,mixed>
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_graph_run(\King\Inference\Model $model, array $graph, ?array $options = null): array {}

    /**
     * Return the native paged KV-cache layout plan for a loaded model.
     * @param array<string,mixed>|null $request
     * @return array<string,mixed>
     */
    function king_inference_kv_cache_plan(\King\Inference\Model $model, ?array $request = null): array {}

    /**
     * Start token streaming through the configured King inference backend for
     * a loaded model. Set `openai_compatible` or
     * `format=openai_chat_completions` in request/options to receive
     * Chat-Completions-style streaming chunks from `king_inference_next()`.
     * `openai_compatible` must be a boolean and `format` must be one of
     * `openai`, `openai_chat`, or `openai_chat_completions` when provided.
     * Native graph streams require `graph` as an object array, `graphs` as a
     * list array, and `graph_options` as an object array when provided. GPU
     * streams perform fresh thermal and optional power preflight immediately
     * before backend run admission and expose those readings through stream
     * start events and `King\Inference\Stream::getMetrics()`. Active GPU
     * streams are aborted when the configured thermal or power ceiling is
     * reached, and native CUDA prompt decoding checks those guardrails from the
     * token loop. Internal GPU stream
     * contract diagnostics are emitted only when server-side stream options set
     * `include_stream_diagnostics=true` or
     * `diagnostics.stream_contracts=true`.
     * @param array<string,mixed> $request
     * @param array<string,mixed>|null $options
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_stream(\King\Inference\Model $model, array $request, ?array $options = null): \King\Inference\Stream {}

    /**
     * Start a live OpenAI-compatible Chat Completions stream for a loaded King
     * model. Unlike `king_inference_openai_chat_http_response()` this returns
     * the stream object immediately so an HTTP router can flush each
     * `king_inference_next()` chunk as SSE instead of buffering the full body.
     * The payload is the decoded Chat Completions JSON object. Native OpenAI
     * streams return token-content chunks immediately and do not emit a
     * leading role-only chunk before the first native token.
     * @param array<string,mixed> $payload
     * @param array<string,mixed>|null $options
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_openai_chat_stream(\King\Inference\Model $model, array $payload, ?array $options = null): \King\Inference\Stream {}

    /**
     * Handle one OpenAI-compatible `POST /v1/chat/completions` HTTP request
     * and return a King HTTP server response array. The request body must be a
     * JSON string containing a Chat Completions object with `messages`;
     * `stream=true` returns a bounded `text/event-stream` body, otherwise an
     * OpenAI-shaped `chat.completion` JSON body. `n` may be omitted or set to
     * `1`; higher choice counts are rejected instead of being silently
     * collapsed. Tool/function request fields are accepted as model context
     * and logged, but not executed until a real King MCP tool path is bound to
     * the route. Multimodal/audio output, prediction hints, and logprob output
     * are rejected by the local generation route until those features have a
     * real King execution path.
     * GPU models return an explicit readiness refusal while generation is not
     * ready instead of silently falling back to CPU.
     * Options include
     * `read_timeout_ms`, `max_events`, and `max_idle_events` for the bounded
     * drain window, defaulting to `250`, `4096`, and `240`, plus
     * `max_chat_messages`, defaulting to `256`. Router drain controls and
     * limits must be positive integers.
     * @param array<string,mixed> $request
     * @param array<string,mixed>|null $options
     * @return array{status:int,headers:array<string,string>,body:string}
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_openai_chat_http_response(\King\Inference\Model $model, array $request, ?array $options = null): array {}

    /**
     * Route one OpenAI-compatible HTTP request against a registry of loaded
     * King inference models. Supported routes are `GET /v1/models`,
     * `GET /v1/models/{model}`, `POST /v1/chat/completions`,
     * `POST /v1/responses`, legacy `POST /v1/completions`, and
     * `POST /v1/embeddings`. POST routes require `body` to be a JSON string
     * containing a JSON object; missing, empty, array, or scalar request bodies
     * are rejected before model selection.
     * For generation requests, the JSON `model` field selects a string key
     * from `$models`, the model name stored in the loaded King model, or the
     * listed OpenAI model id. If exactly one model is registered, `model` may
     * be omitted. Registered models must resolve to unique listed OpenAI model
     * ids. Embeddings use the configured `embedding_tensor` or a known
     * GGUF token embedding tensor and return float vectors or base64-encoded
     * Float32LE vectors. Embedding requests may set `dimensions` when a
     * bounded prefix of the native embedding width is required. Embedding
     * inputs, tokens, and dimensions are bounded by `max_embedding_inputs`,
     * `max_embedding_tokens`, and `max_embedding_dimensions`, defaulting to
     * `2048`, `8192`, and `8192`.
     * Chat Completions and legacy Completions accept `n` only when it is `1`.
     * Active tool, multimodal, prediction, reasoning, best-of, echo, suffix,
     * continuation, include-filter, and logprob feature requests are rejected
     * by local generation routes instead of being silently ignored.
     * Chat Completions message arrays are bounded by `max_chat_messages`,
     * defaulting to `256`. Responses input item lists are bounded by
     * `max_response_input_items`, defaulting to `256`; Responses
     * `instructions` must be a non-empty string when provided.
     * Legacy Completions prompt arrays are bounded by `max_completion_prompts`
     * in `$options`, defaulting to `128`. `read_timeout_ms`, `max_events`, and
     * `max_idle_events` default to `250`, `4096`, and `240` and must be
     * positive integers like the router limits. `stream_options`,
     * `response_format`, and native `graph_options` must be JSON objects when
     * provided; native `graphs` remains the explicit graph sequence array.
     * Model-listing option
     * `owned_by` overrides model config owners and must be a non-empty string
     * when provided. Model listing responses always include integer
     * `created`; `x_king.created_config_valid` reports whether model config
     * provided a usable non-negative integer timestamp. GPU generation
     * readiness must be read from `x_king.openai_generation`,
     * `x_king.readiness.openai_generation_ready`, and
     * `x_king.client_capabilities`, not from the static backend capability
     * map alone.
     * @param array<string|int,\King\Inference\Model> $models
     * @param array<string,mixed> $request
     * @param array<string,mixed>|null $options
     * @return array{status:int,headers:array<string,string>,body:string}
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_inference_openai_http_response(array $models, array $request, ?array $options = null): array {}

    /**
     * Read the next inference stream event. Native events use `type=start`,
     * `token`, `stderr`, `done`, or `cancelled`; OpenAI-compatible streams
     * return `chat.completion.chunk`-style arrays. The start event carries
     * `backend`, `native_stream`, `pid`, and GPU thermal/power-preflight
     * fields where applicable. Thermal or power ceiling aborts terminate the
     * stream and are exposed through `King\Inference\Stream::getMetrics()`.
     * @return array<string,mixed>|null
     */
    function king_inference_next(\King\Inference\Stream $stream, ?int $timeout_ms = null): ?array {}

    /**
     * Start one asynchronous read against an inference stream. The awaitable
     * resolves with the next event or terminal null when the stream is done.
     */
    function king_inference_next_async(\King\Inference\Stream $stream, ?int $timeout_ms = null): \King\Awaitable {}

    /**
     * Cancel an active inference stream and release backend resources.
     */
    function king_inference_cancel(\King\Inference\Stream $stream): bool {}

    /**
     * Telemetry runtime status, queue pressure, and self-observation counters.
     * @return array{
     *   initialized:bool,
     *   flush_count:int,
     *   active_metrics:int,
     *   queue_size:int,
     *   export_success_count:int,
     *   export_failure_count:int,
     *   queue_drop_count:int,
     *   pending_entry_limit:int,
     *   pending_span_count:int,
     *   pending_log_count:int,
     *   pending_drop_count:int,
     *   queue_bytes:int,
     *   pending_bytes:int,
     *   memory_bytes:int,
     *   memory_byte_limit:int,
     *   queue_high_watermark:int,
     *   queue_high_water_bytes:int,
     *   memory_high_water_bytes:int,
     *   retry_requeue_count:int
     * }
     */
    function king_telemetry_get_status(): array {}

    /**
     * Telemetry live metric registry keyed by metric name until the next flush.
     * @return array<string,array<string,mixed>>
     */
    function king_telemetry_get_metrics(): array {}

    /**
     * Initialize the active telemetry runtime from an inline config array.
     * @param array<string,mixed> $config
     */
    function king_telemetry_init(array $config): bool {}

    /**
     * Start one local telemetry span and return its active span identifier.
     * @param array<string,mixed>|null $attributes
     */
    function king_telemetry_start_span(string $operation_name, ?array $attributes = null, ?string $parent_span_id = null): string {}

    /**
     * End one local telemetry span and optionally merge final attributes.
     * @param array<string,mixed>|null $final_attributes
     */
    function king_telemetry_end_span(string $span_id, ?array $final_attributes = null): bool {}

    /**
     * Record one metric datapoint in the active telemetry runtime.
     * Omitting the metric type uses counter semantics.
     * @param array<string,string>|null $labels
     */
    function king_telemetry_record_metric(string $metric_name, float $value, ?array $labels = null, string $metric_type = 'counter'): bool {}

    /**
     * Record one structured log entry in the active telemetry runtime.
     * Fresh logs stay pending until flush captures them into an export batch.
     * @param array<string,mixed>|null $attributes
     */
    function king_telemetry_log(string $level, string $message, ?array $attributes = null): bool {}

    /**
     * Flushes pending telemetry in one bounded export attempt and reports the
     * signals captured into that pass.
     * @return array{
     *   spans_exported:int,
     *   metrics_exported:int,
     *   logs_exported:int,
     *   export_timestamp:int
     * }
     */
    function king_telemetry_flush(): array {}

    /**
     * Current telemetry trace context for the active runtime.
     * Returns the live current-span snapshot, or null when no span is active.
     * @return array<string,mixed>|null
     */
    function king_telemetry_get_trace_context(): ?array {}

    /**
     * Returns the provided headers unchanged until outgoing trace-context
     * injection is finalized.
     * @param array<string,string>|null $headers
     * @return array<string,string>
     */
    function king_telemetry_inject_context(?array $headers = null): array {}

    /**
     * Returns false until incoming trace-context extraction is finalized.
     * @param array<string,string> $headers
     */
    function king_telemetry_extract_context(array $headers): bool {}

    /**
     * Object-store and CDN status from active config.
     * @return array{
     *   object_store: array{
     *     enabled:bool,
     *     redundancy_mode:string,
     *     replication_factor:int,
     *     chunk_size_mb:int,
     *     metadata_agent_uri:string,
     *     node_discovery_mode:string,
     *     metadata_cache_enabled:bool,
     *     metadata_cache_ttl_sec:int,
     *     metadata_cache_max_entries:int,
     *     directstorage_enabled:bool,
     *     local_registry_initialized:bool,
     *     runtime_initialized:bool,
     *     runtime_primary_backend:string,
     *     runtime_storage_root_path:string,
     *     runtime_max_storage_size_bytes:int,
     *     runtime_capacity_mode:string,
     *     runtime_capacity_scope:string,
     *     runtime_capacity_enforced:bool,
     *     runtime_capacity_available_bytes:int|null,
     *     runtime_replication_factor:int,
     *     runtime_chunk_size_kb:int,
     *     runtime_metadata_cache_entries:int,
     *     runtime_metadata_cache_eviction_count:int,
     *     object_count:int,
     *     stored_bytes:int,
     *     latest_object_at:int|null
     *   },
     *   cdn: array{
     *     enabled:bool,
     *     cache_mode:string,
     *     cache_memory_limit_mb:int,
     *     default_ttl_sec:int,
     *     max_object_size_mb:int,
     *     origin_mcp_endpoint:string,
     *     origin_http_endpoint:string,
     *     origin_request_timeout_ms:int,
     *     serve_stale_on_error:bool,
     *     allowed_http_methods:string,
     *     local_cache_initialized:bool,
     *     runtime_initialized:bool,
     *     runtime_enabled:bool,
     *     runtime_cache_size_mb:int,
     *     runtime_default_ttl_sec:int,
     *     cached_object_count:int,
     *     cached_bytes:int,
     *     retained_object_count:int,
     *     metadata_only_object_count:int,
     *     retained_bytes:int,
     *     served_count:int,
     *     stale_serve_count:int,
     *     eviction_count:int,
     *     expiration_count:int,
     *     invalidation_count:int,
     *     latest_cached_at:int|null,
     *     latest_served_at:int|null
     *   }
     * }
     *
     * The CDN stats separate live resident inventory
     * (`cached_*`, `retained_*`, `metadata_only_object_count`) from
     * process-local lifecycle counters
     * (`served_count`, `stale_serve_count`, `eviction_count`,
     * `expiration_count`, `invalidation_count`). After a real process restart
     * those counters begin empty again and only repopulate after fresh warms,
     * invalidations, expirations, or full backend reads in that new process.
     */
    function king_object_store_get_stats(): array {}

    /**
     * Caches an existing object-store entry in the runtime CDN cache.
     * The runtime prefers committed backend metadata paths and only falls back
     * to payload reads when size metadata cannot be proven. The process-local
     * CDN registry honors the active `cdn.cache_memory_limit_mb` budget by
     * evicting older entries before it grows without bound, so this call
     * returns `false` both on ordinary miss and when the runtime cannot keep
     * the requested entry admitted under the current memory ceiling. Large
     * objects can still stay admitted as metadata-only cache markers when
     * their size can be proven without retaining the full body in memory.
     * @param array{ttl_sec?:int}|null $options
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_cdn_cache_object(string $object_id, ?array $options = null): bool {}

    /**
     * Invalidates one cached object or clears the full local runtime CDN cache.
     * Returns the number of removed cache entries.
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_cdn_invalidate_cache(?string $object_id = null): int {}

    /**
     * Explicit CDN edge-node inventory known to the active runtime.
     * Returned nodes are not synthesized from a count-only config and report
     * live reachability in `is_healthy`.
     * @return list<array<string,mixed>>
     */
    function king_cdn_get_edge_nodes(): array {}

    /**
     * Autoscaling runtime status for the active controller/process.
     * `provider_mode` is honest about current depth:
     * `hetzner_active` when a controller token is configured,
     * `hetzner_readonly` when the Hetzner backend is selected without a token,
     * and simulated modes for every non-Hetzner provider path.
     * @return array{
     *   initialized:bool,
     *   monitoring_active:bool,
     *   current_instances:int,
     *   provider:string,
     *   provider_mode:string,
     *   controller_token_configured:bool,
     *   managed_nodes:int,
     *   active_managed_nodes:int,
     *   provisioned_managed_nodes:int,
     *   registered_managed_nodes:int,
     *   draining_managed_nodes:int,
     *   cooldown_remaining_sec:int,
     *   last_monitor_tick_at:int,
     *   action_count:int,
     *   api_endpoint:string,
     *   state_path:string,
     *   last_action_kind:string,
     *   last_signal_source:string,
     *   last_decision_reason:string,
     *   last_monitor_decision:string,
     *   last_monitor_signal_snapshot:array{
     *     cpu_utilization:float,
     *     memory_utilization:float,
     *     active_connections:int,
     *     requests_per_second:int,
     *     response_time_ms:int,
     *     queue_depth:int,
     *     timestamp:int
     *   },
     *   last_monitor_decision_details:array{
     *     blocked_by_cooldown:bool,
     *     live_signals:list<string>,
     *     scale_up_signals:list<string>,
     *     scale_down_ready_signals:list<string>,
     *     hold_blockers:list<string>
     *   },
     *   last_error:string,
     *   last_warning:string
     * }
     */
    function king_autoscaling_get_status(): array {}

    /**
     * Autoscaling metrics collected by the active runtime.
     * @return array{
     *   cpu_utilization:float,
     *   memory_utilization:float,
     *   active_connections:int,
     *   requests_per_second:int,
     *   response_time_ms:int,
     *   queue_depth:int,
     *   timestamp:int
     * }
     */
    function king_autoscaling_get_metrics(): array {}

    /**
     * Initialize the active autoscaling runtime from an inline config array.
     * The provider contract stays generic, but only the Hetzner path is
     * production-honest in-tree today; other providers intentionally remain
     * simulated behind the same interface. Cloud API tokens stay
     * `php.ini`-only and are not accepted through this userland config.
     * @param array<string,mixed> $config
     */
    function king_autoscaling_init(array $config): bool {}

    /**
     * Start the active local autoscaling monitoring loop.
     * In the current runtime each call also executes one synchronous
     * controller tick because there is no detached background worker yet.
     */
    function king_autoscaling_start_monitoring(): bool {}

    /**
     * Stop the active local autoscaling monitoring loop.
     */
    function king_autoscaling_stop_monitoring(): bool {}

    /**
     * Return the current managed-node inventory for the active autoscaling runtime.
     * Hetzner nodes stay `provisioned` until they register back and only become
     * traffic-bearing after an explicit ready transition.
     * @return list<array{
     *   server_id:int,
     *   name:string,
     *   provider_status:string,
     *   lifecycle:string,
     *   active:bool,
     *   created_at:int,
     *   registered_at:int,
     *   ready_at:int,
     *   draining_at:int,
     *   deleted_at:int
     * }>
     */
    function king_autoscaling_get_nodes(): array {}

    /**
     * Trigger a local autoscaling scale-up decision.
     */
    function king_autoscaling_scale_up(int $instances = 1): bool {}

    /**
     * Trigger a local autoscaling scale-down decision.
     */
    function king_autoscaling_scale_down(int $instances = 1): bool {}

    /**
     * Mark one provisioned managed node as registered with the controller.
     */
    function king_autoscaling_register_node(int $server_id, ?string $name = null): bool {}

    /**
     * Admit one registered managed node into the ready pool.
     */
    function king_autoscaling_mark_node_ready(int $server_id): bool {}

    /**
     * Drain one ready managed node before provider-side termination.
     */
    function king_autoscaling_drain_node(int $server_id): bool {}

    /**
     * Initializes the local semantic-DNS core/runtime config snapshot.
     * Supported keys include bind/port, TTL/discovery limits, semantic mode,
     * mother-node URI, durable `state_path`, and optional `routing_policies`.
     * @param array<string,mixed> $config
     * @throws \King\ValidationException|\King\SystemException
     */
    function king_semantic_dns_init(array $config): bool {}

    /**
     * Starts the local semantic-DNS server-state slice and bounded UDP DNS
     * listener for the active runtime.
     * @throws \King\RuntimeException
     */
    function king_semantic_dns_start_server(): bool {}

    /**
     * Process one bounded local DNS-shaped query against the active
     * semantic-DNS runtime.
     * This remains the local helper surface alongside the live UDP listener.
     * @throws \King\ValidationException|\King\RuntimeException
     */
    function king_semantic_dns_query(string $query, int $max_response_bytes = 256): string {}

    /**
     * Semantic-DNS topology snapshot for the active runtime.
     * Registered services and mother nodes are exposed from the local
     * in-memory runtime registries.
     * @return array{
     *   services:list<array<string,mixed>>,
     *   mother_nodes:list<array<string,mixed>>,
     *   statistics:array{
     *     total_services:int,
     *     healthy_services:int,
     *     degraded_services:int,
     *     unhealthy_services:int,
     *     mother_nodes:int,
     *     discovered_mother_nodes:int,
     *     synced_mother_nodes:int,
     *     start_count:int,
     *     processed_queries:int,
     *     server_active:int
     *   },
     *   topology_generated_at:int
     * }
     */
    function king_semantic_dns_get_service_topology(): array {}

    /**
     * Registers a semantic-DNS service record in the active runtime.
     * Required keys: `service_id`, `service_name`, `service_type`, `hostname`,
     * and `port`. Optional keys: `status`, `current_load_percent`,
     * `active_connections`, `total_requests`, and scalar `attributes`.
     * @param array<string,mixed> $service_info
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_semantic_dns_register_service(array $service_info): bool {}

    /**
     * Registers a semantic-DNS mother node in the active runtime.
     * Required keys: `node_id`, `hostname`, and `port`. Optional keys:
     * `status`, `managed_services_count`, and `trust_score`.
     * @param array<string,mixed> $mother_node_info
     * @throws \King\ValidationException|\King\RuntimeException|\King\SystemException
     */
    function king_semantic_dns_register_mother_node(array $mother_node_info): bool {}

    /**
     * Semantic-DNS service discovery snapshot for the active runtime.
     * Returns routeable registered services that match the requested
     * `service_type` and any scalar criteria. When no routeable service is
     * registered, `services` is a stable empty list and `service_count` is `0`.
     * @param array<string,mixed>|null $criteria
     * @return array{
     *   services:list<array<string,mixed>>,
     *   service_type:string,
     *   discovered_at:int,
     *   service_count:int
     * }
     */
    function king_semantic_dns_discover_service(string $service_type, ?array $criteria = null): array {}

    /**
     * Semantic-DNS routing decision for the active runtime.
     * Returns the best registered healthy/degraded service for the requested
     * name, or the stable no-route response when none matches.
     * @param array<string,mixed>|null $client_info
     * @return array<string,mixed>
     */
    function king_semantic_dns_get_optimal_route(string $service_name, ?array $client_info = null): array {}

    /**
     * Updates the status of a registered semantic-DNS service in the active
     * runtime and may also patch live load counters.
     * @param array{
     *   current_load_percent?:int,
     *   active_connections?:int,
     *   total_requests?:int
     * }|null $metrics
     * @throws \King\ValidationException
     */
    function king_semantic_dns_update_service_status(string $service_id, string $status, ?array $metrics = null): bool {}

    /**
     * System health summary for the active runtime.
     * @return array{
     *   overall_healthy:bool,
     *   build:string,
     *   version:string,
     *   config_override_allowed:bool
     * }
     */
    function king_system_health_check(): array {}

    /**
     * Initialize the active system-integration runtime from an inline config
     * array and materialize the coordinated component snapshot. The returned
     * runtime may remain in aggregate `starting` until the ordered component
     * startup waves have finished. When `state_root_path` is provided, King
     * also persists a small coordinator-state file under that root so a later
     * process can detect and recover an unclean prior node loss for the same
     * cluster/node coordination scope.
     * @param array<string,mixed> $config
     */
    function king_system_init(array $config): bool {}

    /**
     * System status summary for the active runtime.
     * The aggregate `lifecycle` is one of `stopped`, `starting`, `ready`,
     * `draining`, or `failed`.
     * @return array{
     *   initialized:bool,
     *   lifecycle:string,
     *   component_count:int,
     *   components: array<string,array{
     *     status:string,
     *     ready:bool,
     *     readiness_reason:string,
     *     readiness_blocking:bool,
     *     requests_handled:int,
     *     errors_encountered:int,
     *     last_health_check:int,
     *     up_for_seconds:int,
     *     shutdown_order:int,
     *     shutdown_dependents:list<string>,
     *     shutdown_pending_dependents:list<string>,
     *     shutdown_ready_to_stop:bool,
     *     startup_order:int,
     *     startup_dependencies:list<string>,
     *     startup_pending_dependencies:list<string>,
     *     startup_ready_to_start:bool
     *   }>,
     *   components_ready:int,
     *   components_draining:int,
     *   readiness_blocker_count:int,
     *   readiness_blockers: array<string,array{
     *     status:string,
     *     readiness_reason:string
     *   }>,
     *   drain_intent: array{
     *     requested:bool,
     *     active:bool,
     *     reason:string,
     *     requested_at:int,
     *     target_lifecycle:?string,
     *     target_component_count:int,
     *     target_components:list<string>
     *   },
     *   allowed_lifecycle_transitions:list<string>,
     *   recovery: array{
     *     active:bool,
     *     recovered:bool,
     *     reason:string,
     *     source_node_id:?string,
     *     active_node_id:?string,
     *     cluster_id:?string,
     *     coordinator_state_present:bool,
     *     coordinator_state_status:string,
     *     coordinator_state_path:?string,
     *     coordinator_state_version:int,
     *     coordinator_generation:int,
     *     coordinator_created_at:int,
     *     coordinator_last_loaded_at:int,
     *     coordinator_state_error:string
     *   },
     *   startup: array{
     *     catalog_component_count:int,
     *     ordered_components:list<string>,
     *     started_components:list<string>,
     *     pending_components:list<string>,
     *     ready_to_start_components:list<string>,
     *     blocked_components: array<string,list<string>>,
     *     components: array<string,array{
     *       order:int,
     *       dependencies:list<string>,
     *       pending_dependencies:list<string>,
     *       status_visible:bool,
     *       started:bool,
     *       ready_to_start:bool
     *     }>
     *   },
     *   shutdown: array{
     *     drain_first_required:bool,
     *     catalog_component_count:int,
     *     ordered_components:list<string>,
     *     active_components:list<string>,
     *     inactive_components:list<string>,
     *     ready_to_stop_components:list<string>,
     *     blocked_components: array<string,list<string>>,
     *     components: array<string,array{
     *       order:int,
     *       dependents:list<string>,
     *       pending_dependents:list<string>,
     *       status_visible:bool,
     *       started:bool,
     *       ready_to_stop:bool
     *     }>
     *   },
     *   admission: array{
     *     process_requests:bool,
     *     http_listener_accepts:bool,
     *     websocket_upgrades:bool,
     *     websocket_peer_accepts:bool,
     *     orchestrator_submissions:bool,
     *     file_worker_claims:bool,
     *     file_worker_resumes:bool,
     *     remote_peer_dispatches:bool,
     *     remote_peer_resumes:bool
     *   },
     *   health_check_interval_seconds:int
     * }
     */
    function king_system_get_status(): array {}

    /**
     * System metrics snapshot for the active runtime.
     * @return array{
     *   resource_metrics: array{
     *     memory_usage_bytes:int,
     *     memory_peak_bytes:int
     *   },
     *   metrics_collected_at:int
     * }
     */
    function king_system_get_metrics(): array {}

    /**
     * Small system performance snapshot for the active runtime.
     * No-arg getter.
     * @return array{
     *   performance_overview: array{
     *     build:string,
     *     memory_usage_mb:int,
     *     memory_peak_mb:int
     *   },
     *   component_performance: array<string,array<string,mixed>>,
     *   recommendations: list<string>,
     *   report_generated_at:int
     * }
     */
    function king_system_get_performance_report(): array {}

    /**
     * Small per-component descriptor for the active runtime.
     * Accepted names currently mirror the archived component inventory:
     * `config`, `client`, `server`, `semantic_dns`, `object_store`, `cdn`,
     * `telemetry`, `autoscaling`, `mcp`, `iibin`, `pipeline_orchestrator`.
     * @return array{
     *   name:string,
     *   build:string,
     *   version:string,
     *   implementation:string,
     *   configuration:array<string,mixed>,
     *   info_generated_at:int
     * }|false
     */
    function king_system_get_component_info(string $name): array|false {}

    /**
     * Process one normalized request payload through the active system
     * integration runtime.
     * @param array<string,mixed> $request_data
     * @return array<string,mixed>
     */
    function king_system_process_request(array $request_data): array {}

    /**
     * Restart one named local system component inside the active runtime.
     */
    function king_system_restart_component(string $name): bool {}

    /**
     * Inject one named component failure into the active coordinated runtime.
     */
    function king_system_fail_component(string $name): bool {}

    /**
     * Recover the active coordinated runtime from aggregate `failed` back
     * through the ordered drain/start path toward `ready`.
     */
    function king_system_recover(): bool {}

    /**
     * Shut down the active system-integration runtime and coordinated
     * component snapshots.
     */
    function king_system_shutdown(): bool {}

    /**
     * Execute the current local pipeline-orchestrator runtime over the
     * provided initial data and normalized step list.
     * This local path is unavailable when
     * `king.orchestrator_execution_backend=file_worker`; in that mode the
     * run must be queued via `king_pipeline_orchestrator_dispatch()` and
     * consumed by `king_pipeline_orchestrator_worker_run_next()`. When
     * `king.orchestrator_execution_backend=remote_peer`, the controller
     * sends the run to the configured remote host/port worker peer, still
     * persists the run snapshot locally, and now includes any durable
     * userland `handler_boundary` plus tool-config snapshot needed for remote
     * replay. The remote peer must still satisfy its own process-local
     * handler registration before it can execute those boundary-marked steps.
     * On the local backend, handlers
     * bound through `king_pipeline_orchestrator_register_handler()` execute in
     * the current process and the runtime persists the latest local payload
     * plus completed-step progress after each completed local step. When one
     * of those userland-backed steps fails, the persisted run snapshot now
     * classifies the fault explicitly as `validation`, `runtime`, `timeout`,
     * `backend`, or `missing_handler` instead of flattening it into a generic
     * backend string. When the coordinated `king_system_init()` runtime is
     * active, new local submissions also require aggregate
     * `orchestrator_submissions` readiness, and `remote_peer` dispatch also
     * requires aggregate `remote_peer_dispatches` readiness; standalone
     * orchestrator use without the coordinated runtime remains available.
     * @param array<int,array<string,mixed>> $pipeline
     * @param array<string,mixed>|null $exec_options
     * @return array<string,mixed>
     */
    function king_pipeline_orchestrator_run(mixed $initial_data, array $pipeline, ?array $exec_options = null): array {}

    function king_pipeline_orchestrator_run_async(mixed $initial_data, array $pipeline, ?array $exec_options = null): \King\Awaitable {}

    /**
     * Queue one pipeline run onto the configured file-worker backend.
     * Requires `king.orchestrator_execution_backend=file_worker` plus a
     * non-empty `king.orchestrator_worker_queue_path`.
     * @param array<int,array<string,mixed>> $pipeline
     * @param array<string,mixed>|null $exec_options
     * @return array<string,mixed>
     */
    function king_pipeline_orchestrator_dispatch(mixed $initial_data, array $pipeline, ?array $exec_options = null): array {}

    function king_pipeline_orchestrator_dispatch_async(mixed $initial_data, array $pipeline, ?array $exec_options = null): \King\Awaitable {}

    /**
     * Register or replace one tool definition in the active pipeline
     * orchestrator registry.
     * This stores the durable tool name and configuration snapshot only.
     * It does not register a PHP callable or claim closure/object/resource
     * serialization across restart, file-worker, or remote-peer boundaries;
     * executable userland handler binding is a separate contract. The durable
     * cross-boundary handler identity is the tool-name string itself; any
     * later public handler API must bind executable handlers again inside the
     * exact process that will execute that tool. Unsupported non-rehydratable
     * forms such as captured closures, resource-backed callables, and
     * controller-memory-dependent handlers belong outside that durable
     * contract and must fail closed.
     * @param array<string,mixed> $config
     */
    function king_pipeline_orchestrator_register_tool(string $tool_name, array $config): bool {}

    /**
     * Register or replace one executable userland handler for a previously
     * registered orchestrator tool name inside the current PHP process.
     * This binding is process-local runtime state only. It is not persisted
     * into orchestrator state, replayed across restart, or transported to a
     * file worker or remote peer automatically. Replacement processes must
     * bind their own handlers again for the same durable tool-name identity.
     * On the `remote_peer` backend, controller-side registration only marks
     * the durable boundary the controller may later send to the peer; it does
     * not satisfy remote execution readiness by itself.
     * On the local backend the callable receives one context array with
     * top-level keys `input`, `tool`, `run`, and `step`, plus the legacy
     * `run_id` alias. The callable must return one array containing key
     * `output`, and `output` must be the next array payload. Handler-thrown
     * validation, runtime, and timeout failures now remain distinguishable in
     * persisted run classification instead of collapsing into one generic
     * backend result.
     */
    function king_pipeline_orchestrator_register_handler(string $tool_name, callable $handler): bool {}

    /**
     * Configure the active pipeline-orchestrator logging snapshot.
     * @param array<string,mixed> $config
     */
    function king_pipeline_orchestrator_configure_logging(array $config): bool {}

    /**
     * Claim and execute the next queued file-worker run from the configured
     * orchestrator queue. Returns `false` when the queue is empty.
     * Persisted tool definitions and run state rehydrate here, but the current
     * public surface does not claim that handlers registered through
     * `king_pipeline_orchestrator_register_handler()` were persisted with the
     * run. Worker processes must therefore bind the relevant tool handlers
     * again before they claim executable work. Userland-backed queued run
     * snapshots may expose a durable `handler_boundary` with tool-name
     * references and step indexes, but that boundary is still not executable
     * handler state. Ready workers now execute those boundary-marked steps
     * through the re-registered handlers and persist the latest payload plus
     * completed-step progress after each completed step; workers without those
     * handlers skip the queued or recovered run before claim/recovery resume
     * instead of failing late inside execution, and unsupported
     * non-rehydratable forms must still fail closed. When the coordinated
     * `king_system_init()` runtime is active, new worker claims and claimed-job
     * recovery also require aggregate `file_worker_claims` or
     * `file_worker_resumes` readiness; standalone file-worker polling without
     * the coordinated runtime remains available.
     * @return array<string,mixed>|false
     */
    function king_pipeline_orchestrator_worker_run_next(): array|false {}

    /**
     * Resume one persisted non-terminal pipeline run after controller
     * restart. This continuation path is for the local and `remote_peer`
     * orchestrator backends. The file-worker backend continues work through
     * `king_pipeline_orchestrator_worker_run_next()`. Handlers registered
     * through `king_pipeline_orchestrator_register_handler()` are process-local
     * and must be bound again inside the restarted process before continuation.
     * On the local backend, continuation resumes from the persisted local
     * payload and completed-step progress instead of replaying already
     * completed local steps. On the `remote_peer` backend, continuation
     * re-sends only the durable handler boundary plus tool-config snapshot to
     * the configured peer; the restarted controller still does not transport
     * old PHP callable state across the network. Missing peer-local handler
     * readiness is therefore reported as `missing_handler`, not as borrowed
     * controller execution state. When the coordinated `king_system_init()`
     * runtime is active, `remote_peer` continuation also requires aggregate
     * `remote_peer_resumes` readiness; standalone resume without the
     * coordinated runtime remains available.
     * @return array<string,mixed>
     */
    function king_pipeline_orchestrator_resume_run(string $run_id): array {}

    /**
     * Read one persisted pipeline-run snapshot from the active orchestrator
     * state registry, including explicit `error_classification` and per-step
     * `steps` status snapshots plus the caller-managed `compensation` contract
     * for failed multi-step runs when present. Userland-backed non-local runs
     * may also expose `handler_boundary`, which carries only the durable
     * tool-name references and step indexes needed for later worker readiness
     * checks or remote-peer replay. Userland-backed failure categories now
     * remain explicit across local, file-worker, and remote-peer execution:
     * `validation`, `runtime`, `timeout`, `backend`, and `missing_handler`
     * stay step-owned where honest, while control-path cancellation remains a
     * run-scope `cancelled` classification.
     * @return array<string,mixed>|false
     */
    function king_pipeline_orchestrator_get_run(string $run_id): array|false {}

    /**
     * Request cancellation for one persisted file-worker pipeline run.
     * Returns `false` when the run cannot be cancelled anymore.
     */
    function king_pipeline_orchestrator_cancel_run(string $run_id): bool {}
}

/* The OO surface below mirrors the currently exported runtime classes. */
namespace King {
    /**
     * Base exception for all King errors.
     */
    class Exception extends \Exception {}

    class RuntimeException    extends Exception {}
    class SystemException     extends Exception {}
    class ValidationException extends Exception {}
    class TimeoutException     extends Exception {}
    class NetworkException     extends Exception {}
    class TlsException         extends Exception {}
    class QuicException        extends Exception {}
    class ProtocolException    extends Exception {}
    class StreamException      extends Exception {}

    // Fine-grained stream/transport exceptions (map to internal codes)
    class InvalidStateException      extends StreamException {}
    class UnknownStreamException     extends StreamException {}
    class StreamBlockedException     extends StreamException {}
    class StreamLimitException       extends StreamException {}
    class FinalSizeException         extends StreamException {}
    class StreamStoppedException     extends StreamException {}
    class FinExpectedException       extends StreamException {}
    class InvalidFinStateException   extends StreamException {}
    class DoneException              extends StreamException {}
    class CongestionControlException extends QuicException {}
    class TooManyStreamsException    extends StreamException {}

    // MCP
    class MCPException           extends Exception {}
    class MCPConnectionException extends MCPException {}
    class MCPProtocolException   extends MCPException {}
    class MCPTimeoutException    extends MCPException {}
    class MCPDataException       extends MCPException {}

    // WebSocket
    class WebSocketException           extends Exception {}
    class WebSocketConnectionException extends WebSocketException {}
    class WebSocketProtocolException   extends WebSocketException {}
    class WebSocketTimeoutException    extends WebSocketException {}
    class WebSocketClosedException     extends WebSocketException {}

    /* ===========================
     * Cancellation
     * =========================== */
    final class CancelToken {
        /** Mark this local cancellation token as cancelled. */
        public function cancel(): void {}

        /** Check whether this local cancellation token was already cancelled. */
        public function isCancelled(): bool {}
    }

    final class Awaitable {
        public function await(?int $timeout_ms = null): mixed {}
        public function poll(int $timeout_ms = 0): bool {}
        public function cancel(): bool {}
        public function isPending(): bool {}
        public function isDone(): bool {}
        public function isCancelled(): bool {}
        public function getStatus(): string {}
        public function getOperation(): string {}

        /**
         * Resolve when the first child awaitable reaches a terminal state.
         * @param array<array-key,Awaitable> $awaitables
         */
        public static function any(array $awaitables, ?CancelToken $cancel = null): Awaitable {}

        /**
         * Resolve when all child awaitables reach a terminal state.
         * @param array<array-key,Awaitable> $awaitables
         */
        public static function all(array $awaitables, ?CancelToken $cancel = null): Awaitable {}
    }

    /* ===========================
     * Config
     * =========================== */
    class Config {
        /**
         * Create configuration object.
         * @param array<string,mixed> $options
         */
        public function __construct(?array $options = null) {}

        /**
         * Create configuration object.
         * @param array<string,mixed> $options
         */
        public static function new(array $options = []): static {}

        /**
         * Read a key from the active config snapshot or explicit OO overrides.
         */
        public function get(string $key): mixed {}

        /**
         * Apply a validated override onto the current config snapshot.
         */
        public function set(string $key, mixed $value): void {}

        /**
         * Export the active config snapshot plus explicit OO overrides.
         * @return array<string,mixed>
         */
        public function toArray(): array {}
    }

    /* ===========================
     * QUIC / HTTP/3 (client)
     * =========================== */
    final class Session {
        /**
         * @param ?Config $config
         * @param array<string,mixed> $connect_options e.g. ["sni"=>"example.com"]
         * @throws TlsException|QuicException|ValidationException|NetworkException
         */
        public function __construct(string $host, int $port, ?Config $config = null, array $connect_options = []) {}

        public function isConnected(): bool {}

        /**
         * Allocate a local client-bidirectional stream on the active session kernel.
         * A pending CancelToken is bound to the local stream state and can stop it later.
         * @param array<string,string|string[]> $headers
         * @throws ValidationException|RuntimeException|ProtocolException|StreamException
         */
        public function sendRequest(
            string $method,
            string $path,
            array $headers = [],
            string $body = '',
            ?CancelToken $cancel = null
        ): Stream {}

        /** Drive the event loop; returns true if events processed. */
        public function poll(int $timeout_ms = 0): bool {}

        /** Graceful close (optional app code/reason). */
        public function close(int $code = 0, ?string $reason = null): void {}

        /**
         * @return array{
         *  quic_conns?:int,h3_streams?:int,rx_bytes?:int,tx_bytes?:int,
         *  rtt_ms_p50?:int,rtt_ms_p99?:int,retransmits?:int,zero_rtt?:bool
         * }
         */
        public function stats(): array {}

        /** Negotiated ALPN, e.g. "h3". */
        public function alpn(): string {}

        /** Enable/disable client-side Early Hints handling (103). */
        public function enableEarlyHints(bool $enable = true): void {}
    }

    final class Stream {
        /** Receive the active local response object for this stream and honor optional cancel state. */
        public function receiveResponse(?int $timeout_ms = null, ?CancelToken $cancel = null): ?Response {}

        /** Buffer a request body chunk on the local stream runtime; returns bytes accepted and honors local cancel state. */
        public function send(string $data, ?CancelToken $cancel = null): int {}

        /** Mark the local stream write side as finished, optionally with a final chunk. */
        public function finish(?string $finalData = null): void {}

        /** Check whether the local stream is already closed or locally cancelled. */
        public function isClosed(): bool {}

        /** Close the local stream and record a local cancel intent on the session. */
        public function close(): void {}
    }

    final class Response {
        public function getStatusCode(): int {}

        /** @return array<string,string|string[]> */
        public function getHeaders(): array {}

        /** Read the full response body; streaming responses drain the live HTTP/1 request context. */
        public function getBody(): string {}

        /** Incremental read over either the buffered body or the live HTTP/1 streaming context. */
        public function read(int $length = 8192): string {}

        /** Reflect buffered EOF or the end of the live HTTP/1 streaming context. */
        public function isEndOfBody(): bool {}
    }

    /* ==================================
     * MCP (King internal peer transport)
     * ================================== */
    final class MCP {
        /**
         * Materialize the MCP connection-state wrapper for host, port,
         * optional `King\Config`, and the explicit open/closed lifecycle over
         * the active remote peer socket. `options['default_timeout_ms']` sets
         * the per-connection timeout default; per-call `timeout_ms` overrides
         * it.
         * @throws ValidationException
         */
        public function __construct(string $host, int $port, ?Config $config = null, ?array $options = null) {}

        /**
         * Unary RPC call over the MCP connection-state wrapper.
         * Closed connections and already cancelled tokens fail deterministically;
         * otherwise the active runtime exchanges the request with the remote
         * peer and returns the normalized response payload.
         * @throws RuntimeException|ValidationException|MCPConnectionException|MCPProtocolException|MCPTimeoutException
         */
        public function request(string $service, string $method, string $payload, ?CancelToken $cancel = null, ?array $options = null): string {}

        public function requestAsync(string $service, string $method, string $payload, ?CancelToken $cancel = null, ?array $options = null): Awaitable {}

        /**
         * IIBIN-aware unary call over King's internal line-framed MCP peer
         * transport. The route contract is read from the connection's
         * `King\Config` snapshot under `mcp.iibin_routes`; callers pass only
         * the structured data for the configured request schema.
         *
         * @return array<string,mixed>|object|string
         * @throws RuntimeException|ValidationException|MCPConnectionException|MCPProtocolException|MCPTimeoutException
         */
        public function requestIibin(string $service, string $method, mixed $data, ?CancelToken $cancel = null, ?array $options = null): array|object|string {}

        public function requestIibinAsync(string $service, string $method, mixed $data, ?CancelToken $cancel = null, ?array $options = null): Awaitable {}

        /**
         * Drain a source stream into the remote MCP transfer store keyed by
         * `(service, method, streamIdentifier)`. The tuple is encoded
         * internally so binary-safe identifiers stay collision-free.
         * @param resource $stream
         * @throws RuntimeException|ValidationException|MCPConnectionException|MCPProtocolException|MCPTimeoutException|MCPDataException
         */
        public function uploadFromStream(string $service, string $method, string $streamIdentifier, $stream, ?array $options = null): void {}

        /**
         * Resolve a previously uploaded remote MCP transfer by treating
         * `$payload` as the opaque collision-free transfer identifier and
         * write the fetched bytes into the provided destination stream.
         * @param resource $stream
         * @throws RuntimeException|ValidationException|MCPConnectionException|MCPProtocolException|MCPTimeoutException|MCPDataException
         */
        public function downloadToStream(string $service, string $method, string $payload, $stream, ?array $options = null): void {}

        /** Close the MCP connection state and active remote peer socket. */
        public function close(): void {}
    }

    /**
     * Public MCP server surface for JSON-RPC stdio and Streamable HTTP.
     */
    final class MCPServer {
        /**
         * @param array<string,mixed> $definition
         * Supported creation options are `streamable_http.prefer_sse` and
         * `streamable_http.allowed_origins`, with top-level shortcuts
         * `prefer_sse` and `allowed_origins`.
         * @param array<string,mixed>|null $options
         */
        public function __construct(array $definition, ?array $options = null) {}

        /**
         * @param string|array<string,mixed> $message
         * @param array<string,mixed>|null $context
         */
        public function handleJsonRpc(mixed $message, ?array $context = null): ?string {}

        /**
         * @param array<string,mixed> $request
         * @param array<string,mixed>|null $context
         * @return array{status:int,headers:array<string,string>,body:string}
         */
        public function handleHttp(array $request, ?array $context = null): array {}

        /**
         * @param array<string,mixed>|null $options
         */
        public function runStdio(?array $options = null): bool {}
    }

    /* ===========================
     * Pipeline Orchestrator
     * =========================== */
    final class PipelineOrchestrator {
        /**
         * Execute one pipeline on the configured orchestrator backend.
         * @param array<int,array<string,mixed>> $pipeline
         * @param array<string,mixed>|null $execOptions
         * @return array<string,mixed>
         */
        public static function run(mixed $initialData, array $pipeline, ?array $execOptions = null): array {}

        public static function runAsync(mixed $initialData, array $pipeline, ?array $execOptions = null): Awaitable {}

        /**
         * Queue one pipeline run for the file-worker backend.
         * @param array<int,array<string,mixed>> $pipeline
         * @param array<string,mixed>|null $execOptions
         * @return array<string,mixed>
         */
        public static function dispatch(mixed $initialData, array $pipeline, ?array $execOptions = null): array {}

        public static function dispatchAsync(mixed $initialData, array $pipeline, ?array $execOptions = null): Awaitable {}

        /** @param array<string,mixed> $config */
        public static function registerTool(string $toolName, array $config): bool {}

        public static function registerHandler(string $toolName, callable $handler): bool {}

        /** @param array<string,mixed> $config */
        public static function configureLogging(array $config): bool {}

        /** @return array<string,mixed>|false */
        public static function workerRunNext(): array|false {}

        /** @return array<string,mixed> */
        public static function resumeRun(string $runId): array {}

        /** @return array<string,mixed>|false */
        public static function getRun(string $runId): array|false {}

        public static function cancelRun(string $runId): bool {}
    }

    /* ===========================
     * IIBIN (binary serialization)
     * =========================== */
    final class IIBIN {
        /** @param array<string,int> $values */
        public static function defineEnum(string $name, array $values): bool {}

        /** @param array<string,array<string,mixed>> $fields */
        public static function defineSchema(string $name, array $fields): bool {}

        /** @param array<string,mixed>|object $data */
        public static function encode(string $schema, mixed $data): string {}

        /**
         * Encodes multiple same-schema records with the fail-closed batch
         * contract of king_proto_encode_batch().
         * @param list<array<string,mixed>|object> $records
         * @return list<string>
         */
        public static function encodeBatch(string $schema, array $records): array {}

        /**
         * @param bool|string|array<string,string> $decodeAsObject
         * @return array<string,mixed>|object
         */
        public static function decode(string $schema, string $data, bool|string|array $decodeAsObject = false): array|object {}

        /**
         * Decodes multiple same-schema binary records with the fail-closed
         * batch contract of king_proto_decode_batch().
         * @param list<string> $records
         * @param bool|string|array<string,string> $decodeAsObject
         * @return list<array<string,mixed>|object>
         */
        public static function decodeBatch(string $schema, array $records, bool|string|array $decodeAsObject = false): array {}

        public static function isDefined(string $name): bool {}

        public static function isSchemaDefined(string $schema): bool {}

        public static function isEnumDefined(string $name): bool {}

        /** @return list<string> */
        public static function getDefinedSchemas(): array {}

        /** @return list<string> */
        public static function getDefinedEnums(): array {}
    }

    /* ===========================
     * Object Store
     * =========================== */
    final class ObjectStore {
        /** @param array<string,mixed> $config */
        public static function init(array $config): bool {}

        public static function put(string $object_id, string $data, ?array $options = null): bool {}

        public static function putFromStream(string $object_id, mixed $stream, ?array $options = null): bool {}

        public static function beginResumableUpload(string $object_id, ?array $options = null): array {}

        public static function appendResumableUploadChunk(string $upload_id, mixed $stream, ?array $options = null): array {}

        public static function completeResumableUpload(string $upload_id): array {}

        public static function abortResumableUpload(string $upload_id): bool {}

        public static function getResumableUploadStatus(string $upload_id): array|false {}

        public static function get(string $object_id, ?array $options = null): string|false {}

        public static function getToStream(string $object_id, mixed $stream, ?array $options = null): bool {}

        public static function delete(string $object_id): bool {}

        public static function backupObject(string $object_id, string $destination_path): bool {}

        public static function restoreObject(string $object_id, string $source_path): bool {}

        public static function backupAllObjects(string $path, ?array $options = null): bool {}

        public static function restoreAllObjects(string $path): bool {}

        /** @return list<string> */
        public static function listObjects(): array {}

        /** @return array<string,mixed> */
        public static function getStats(): array {}

        /** @return array<string,mixed> */
        public static function optimize(): array {}

        /** @return array<string,mixed> */
        public static function cleanupExpiredObjects(): array {}

        public static function getMetadata(string $object_id): array|false {}
    }

    /* ===========================
     * Autoscaling
     * =========================== */
    final class Autoscaling {
        /** @param array<string,mixed> $config */
        public static function init(array $config): bool {}

        public static function startMonitoring(): bool {}

        public static function stopMonitoring(): bool {}

        /** @return array<string,mixed> */
        public static function getStatus(): array {}

        /** @return array<string,mixed> */
        public static function getMetrics(): array {}

        /** @return list<array<string,mixed>> */
        public static function getNodes(): array {}

        public static function scaleUp(int $instances = 1): bool {}

        public static function scaleDown(int $instances = 1): bool {}

        public static function registerNode(int $server_id, ?string $name = null): bool {}

        public static function markNodeReady(int $server_id): bool {}

        public static function drainNode(int $server_id): bool {}
    }

    /* ===========================
     * Inference
     * =========================== */
    final class Inference {
        /**
         * @param mixed $config null, King\Config, or native King\Config resource
         * @return array<string,mixed>
         */
        public static function runtimeModelConfig(mixed $config = null): array {}

        /**
         * @param mixed $config null, King\Config, or native King\Config resource
         * @return array<string,mixed>
         */
        public static function runtimeModelRegistryConfig(mixed $config = null): array {}

        /**
         * @param mixed $config null, King\Config, or native King\Config resource
         */
        public static function runtimeModelLoad(mixed $config = null): Inference\Model {}

        /**
         * @param array<string,mixed> $payload
         */
        public static function runtimeMiniOpContent(array $payload): ?string {}

        /**
         * @param mixed $config null, King\Config, or native King\Config resource
         * @return array<string,mixed>
         */
        public static function gpuRuntimeStatus(mixed $config = null): array {}

        /**
         * @param mixed $config null, King\Config, or native King\Config resource
         * @param array{with_memory?:bool,with-memory?:bool}|null $options
         * @return array<string,mixed>
         */
        public static function llmCacheStatus(mixed $config = null, ?array $options = null): array {}

        /** @param array<string,mixed> $config */
        public static function loadModel(array $config): Inference\Model {}

        /** @return array<string,mixed> */
        public static function modelInfo(Inference\Model $model): array {}

        /** @return array<string,mixed> */
        public static function tokenize(Inference\Model $model, string $text): array {}

        public static function tokenDecode(Inference\Model $model, int $token_id): string {}

        /**
         * The return payload includes a `terminal` descriptor for final norm
         * and output projection wiring.
         * @param int|array{tokens:array<int,int>} $token
         * @param array{emit_token?:bool,emit_logits?:bool,epsilon?:float,rope_base?:float,sampler?:string,temperature?:float,top_k?:int,top_p?:float,seed?:int,state?:array<string,mixed>}|null $options
         * @return array<string,mixed>
         */
        public static function tokenDecodeGraph(Inference\Model $model, int|array $token, int $position, ?array $options = null): array {}

        /** @return array<string,mixed> */
        public static function tensorView(Inference\Model $model, string $name): array {}

        /**
         * @param array{prefix?:string,limit?:int}|null $options
         * @return array<string,mixed>
         */
        public static function tensorIndex(Inference\Model $model, ?array $options = null): array {}

        /**
         * @param array{offset?:int,count?:int,max_values?:int}|null $options
         * @return array<string,mixed>
         */
        public static function tensorDequantize(Inference\Model $model, string $name, ?array $options = null): array {}

        /**
         * @param list<int|float> $input
         * @param array{row_offset?:int,row_limit?:int,max_output_values?:int,max_input_values?:int,max_operations?:int}|null $options
         * @return array<string,mixed>
         */
        public static function tensorMatmul(Inference\Model $model, string $name, array $input, ?array $options = null): array {}

        /**
         * @param array<string,mixed> $graph
         * @param array{max_vector_values?:int,max_operations?:int}|null $options
         * @return array<string,mixed>
         */
        public static function graphRun(Inference\Model $model, array $graph, ?array $options = null): array {}

        /**
         * @param array<string,mixed>|null $request
         * @return array<string,mixed>
         */
        public static function kvCachePlan(Inference\Model $model, ?array $request = null): array {}

        /**
         * @param array<string,mixed> $request
         * @param array<string,mixed>|null $options
         * `openai_compatible` must be a boolean and `format` must be one of
         * `openai`, `openai_chat`, or `openai_chat_completions` when provided.
         * Native graph streams require `graph` as an object array, `graphs` as
         * a list array, and `graph_options` as an object array when provided.
         * Internal GPU stream contract diagnostics are emitted only when
         * server-side stream options set `include_stream_diagnostics=true` or
         * `diagnostics.stream_contracts=true`.
         */
        public static function stream(Inference\Model $model, array $request, ?array $options = null): Inference\Stream {}

        /**
         * @param array<string,mixed> $request
         * @param array<string,mixed>|null $options
         * @return array{status:int,headers:array<string,string>,body:string}
         */
        public static function openaiChatHttpResponse(Inference\Model $model, array $request, ?array $options = null): array {}

        /**
         * @param array<string|int,Inference\Model> $models
         * @param array<string,mixed> $request
         * @param array<string,mixed>|null $options
         * @return array{status:int,headers:array<string,string>,body:string}
         */
        public static function openaiHttpResponse(array $models, array $request, ?array $options = null): array {}

        /** @return array<string,mixed>|null Native event or OpenAI-compatible chunk. */
        public static function next(Inference\Stream $stream, ?int $timeout_ms = null): ?array {}

        public static function nextAsync(Inference\Stream $stream, ?int $timeout_ms = null): \King\Awaitable {}

        public static function cancel(Inference\Stream $stream): bool {}
    }

}

/* ===========================
 * HTTP Client (1/2/3)
 * =========================== */
namespace King\Client {
    use King\Awaitable;
    use King\CancelToken;
    use King\Config;
    use King\Response;

    /** Unified HTTP client (auto ALPN); version-specific subclasses available. */
    class HttpClient {
        public function __construct(?Config $config = null) {}

        /**
         * @param array<string,string|string[]> $headers
         * A pre-cancelled token aborts before dispatch; live transport cancellation is still pending.
         */
        public function request(string $method, string $url, array $headers = [], string $body = '', ?CancelToken $cancel = null): Response {}

        public function requestAsync(string $method, string $url, array $headers = [], string $body = '', ?CancelToken $cancel = null): Awaitable {}

        public function close(): void {}
    }

    final class Http1Client extends HttpClient {}
    final class Http2Client extends HttpClient {}
    final class Http3Client extends HttpClient {}
}

/* ===========================
 * WebSocket over HTTP/3
 * =========================== */
namespace King\WebSocket {
    use King\Awaitable;
    use King\Config;

    final class Server {
        public function __construct(string $host, int $port, ?Config $config = null) {}
        public function accept(): Connection {}
        /**
         * @return array<string,array{
         *   id:string,
         *   connection_id:string,
         *   remote_addr:string,
         *   protocol?:string,
         *   headers:array<string,string[]>
         * }>
         */
        public function getConnections(): array {}
        public function send(string $connectionId, string $message): void {}
        public function sendBinary(string $connectionId, string $payload): void {}
        public function broadcast(string $message): void {}
        public function broadcastBinary(string $payload): void {}
        public function stop(): void {}
    }

    final class Connection {
        public function __construct(string $url, ?array $headers = null, ?array $options = null) {}
        public function send(string $message): void {}
        public function sendAsync(string $message): Awaitable {}
        public function sendBinary(string $payload): void {}
        public function sendBinaryAsync(string $payload): Awaitable {}
        public function receive(?int $timeout_ms = null): ?string {}
        public function receiveAsync(?int $timeout_ms = null): Awaitable {}
        public function ping(?string $data = null): void {}
        public function close(int $code = 1000, ?string $reason = null): void {}
        /**
         * @return array{
         *   id:string,connection_id:string,remote_addr:string,protocol?:string,headers:array<string,string[]>
         * }
         */
        public function getInfo(): array {}
    }
}

/* ===========================
 * XSLT 2.0/3.0
 * =========================== */
namespace King\XSLT {
    final class Processor {
        /**
         * Supported options are `cwd` and `properties`; unknown options are
         * rejected. Source and stylesheet paths must resolve to readable local
         * files; `cwd` must resolve to a readable and searchable local
         * directory.
         * @param array<string,mixed>|null $options
         */
        public function __construct(?array $options = null) {}

        /**
         * @return array<string,mixed>
         */
        public function getOptions(): array {}

        /**
         * @return array<string,mixed>
         */
        public function engineStatus(): array {}

        /**
         * Supported options are `cwd` and `properties`; unknown options are
         * rejected. Source and stylesheet paths must resolve to readable local
         * files; `cwd` must resolve to a readable and searchable local
         * directory.
         * @param array<string,mixed>|null $options
         * @return array<string,mixed>
         */
        public function transformFile(string $source_path, string $stylesheet_path, ?array $options = null): array {}

        /**
         * Supported options are `cwd` and `properties`; unknown options are
         * rejected. Source and stylesheet paths must resolve to readable local
         * files; `cwd` must resolve to a readable and searchable local
         * directory.
         * Output is written through a temporary sibling file and moved into
         * place only after SaxonC produced a readable result.
         * @param array<string,mixed>|null $options
         * @return array<string,mixed>
         */
        public function transformToFile(string $source_path, string $stylesheet_path, string $output_path, ?array $options = null): array {}
    }
}

/* ===========================
 * Local Quantized Inference
 * =========================== */
namespace King\Inference {
    final class Model {
        /** @param array<string,mixed> $config */
        public function __construct(array $config) {}

        /** @return array<string,mixed> */
        public function info(): array {}

        /** @return array<string,mixed> */
        public function tokenize(string $text): array {}

        public function tokenDecode(int $token_id): string {}

        /**
         * The return payload includes a `terminal` descriptor for final norm
         * and output projection wiring.
         * @param int|array{tokens:array<int,int>} $token
         * @param array{emit_token?:bool,emit_logits?:bool,epsilon?:float,rope_base?:float,sampler?:string,temperature?:float,top_k?:int,top_p?:float,seed?:int,state?:array<string,mixed>}|null $options
         * @return array<string,mixed>
         */
        public function tokenDecodeGraph(int|array $token, int $position, ?array $options = null): array {}

        /** @return array<string,mixed> */
        public function tensorView(string $name): array {}

        /**
         * @param array{prefix?:string,limit?:int}|null $options
         * @return array<string,mixed>
         */
        public function tensorIndex(?array $options = null): array {}

        /**
         * @param array{offset?:int,count?:int,max_values?:int}|null $options
         * @return array<string,mixed>
         */
        public function tensorDequantize(string $name, ?array $options = null): array {}

        /**
         * @param list<int|float> $input
         * @param array{row_offset?:int,row_limit?:int,max_output_values?:int,max_input_values?:int,max_operations?:int}|null $options
         * @return array<string,mixed>
         */
        public function tensorMatmul(string $name, array $input, ?array $options = null): array {}

        /**
         * @param array<string,mixed> $graph
         * @param array{max_vector_values?:int,max_operations?:int}|null $options
         * @return array<string,mixed>
         */
        public function graphRun(array $graph, ?array $options = null): array {}

        /**
         * @param array<string,mixed>|null $request
         * @return array<string,mixed>
         */
        public function kvCachePlan(?array $request = null): array {}
    }

    final class Stream {
        /**
         * @param array<string,mixed> $request
         * @param array<string,mixed>|null $options
         * Set `openai_compatible` or `format=openai_chat_completions` to emit
         * Chat-Completions-style chunks from next(). `openai_compatible` must
         * be a boolean and native graph request shapes are validated before the
         * backend starts.
         */
        public function __construct(Model $model, array $request, ?array $options = null) {}

        /** @return array<string,mixed>|null Native event or OpenAI-compatible chunk. */
        public function next(?int $timeout_ms = null): ?array {}

        public function nextAsync(?int $timeout_ms = null): \King\Awaitable {}

        public function cancel(): bool {}

        public function isDone(): bool {}

        /**
         * @return array<string,mixed> Includes chunk/error counters plus
         * `native_stream`, `native_event_count`, and `native_event_index` for
         * graph-backed native CPU streams.
         */
        public function getMetrics(): array {}
    }
}

/* ===========================
 * RTP / ICE-lite / DTLS-SRTP
 * =========================== */
namespace King\RTP {
    final class Socket {
        public function __construct(string $host, int $port) {}

        /** @return array{ufrag:string,pwd:string} */
        public function iceCredentials(): array {}

        public function dtlsFingerprint(): string {}

        public function acceptDtls(string $ip, int $port, int $timeout_ms = 5000): bool {}

        /**
         * @return array{
         *   ssrc:int,
         *   payload_type:int,
         *   seq:int,
         *   timestamp:int,
         *   marker:bool,
         *   data:string,
         *   from_ip:string,
         *   from_port:int,
         *   ice_consented:bool,
         *   srtp:bool
         * }|false
         */
        public function receive(int $timeout_ms = 0): array|false {}

        public function send(string $host, int $port, string $data): bool {}

        public function close(): void {}

        public function isClosed(): bool {}
    }
}

namespace {
/** Reports application-level cryptographic provider capabilities. */
function king_pqc_capabilities(): array {}

/** Returns whether the active King build includes BoringSSL X-Wing. */
function king_pqc_xwing_available(): bool {}

/** @return array{public_key: string, private_key: string} Binary keys. Treat private_key as secret. */
function king_pqc_xwing_keypair(): array {}

/** @return array{ciphertext: string, shared_secret: string} Binary ciphertext and secret. */
function king_pqc_xwing_encapsulate(string $public_key): array {}

/** Returns a binary 32-byte shared secret. */
function king_pqc_xwing_decapsulate(#[\SensitiveParameter] string $private_key, string $ciphertext): string {}

/** @return array{public_key: string, private_seed: string} Binary public key and 64-byte private seed. */
function king_pqc_mlkem_keypair(int $level): array {}

/** @return array{ciphertext: string, shared_secret: string} Binary ciphertext and secret. */
function king_pqc_mlkem_encapsulate(int $level, string $public_key): array {}

/** Returns a binary 32-byte shared secret. */
function king_pqc_mlkem_decapsulate(int $level, #[\SensitiveParameter] string $private_seed, string $ciphertext): string {}

/** @return array{public_key: string, private_seed: string} Binary public key and 32-byte private seed. */
function king_pqc_mldsa_keypair(int $level): array {}
function king_pqc_mldsa_sign(int $level, #[\SensitiveParameter] string $private_seed, string $message, string $context = ""): string {}
function king_pqc_mldsa_verify(int $level, string $public_key, string $message, string $signature, string $context = ""): bool {}

}
