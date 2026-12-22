/* A PHP handler must explicitly authorize the upgrade and hand over a
 * connected, plaintext WebSocket endpoint after its upstream handshake.
 * Forward wire frames without terminating masking, fragmentation or control
 * frames here. Both directions stop reading when their output is pending. */
static bool king_tcp_ws_request(http_parser *parser, king_server_http3_request_state_t *r)
{
    HashTable *headers = Z_ARRVAL(r->headers);
    zval *upgrade = zend_hash_str_find(headers, ZEND_STRL("upgrade"));
    zval *version = zend_hash_str_find(headers, ZEND_STRL("sec-websocket-version"));
    zval *key = zend_hash_str_find(headers, ZEND_STRL("sec-websocket-key"));
    if (parser->method != HTTP_GET || !(parser->flags & F_CONNECTION_UPGRADE) ||
            !upgrade || Z_TYPE_P(upgrade) != IS_STRING || !zend_string_equals_literal_ci(Z_STR_P(upgrade), "websocket") ||
            !version || Z_TYPE_P(version) != IS_STRING || !zend_string_equals_literal(Z_STR_P(version), "13") ||
            !key || Z_TYPE_P(key) != IS_STRING || Z_STRLEN_P(key) != 24 ||
            zend_hash_str_exists(headers, ZEND_STRL("transfer-encoding")) ||
            zend_hash_str_exists(headers, ZEND_STRL("content-length")) ||
            zend_hash_str_exists(headers, ZEND_STRL("expect"))) return false;
    zend_string *decoded = php_base64_decode_ex((unsigned char *)Z_STRVAL_P(key), 24, true);
    if (!decoded) return false;
    bool ok = ZSTR_LEN(decoded) == 16;
    zend_string_release(decoded);
    return ok;
}

static void king_tcp_ws_switch(king_server_http3_lsquic_stream_state_t *s)
{
    king_tcp_peer *p = s->tcp_peer;
    zval *key = zend_hash_str_find(Z_ARRVAL(s->request->headers), ZEND_STRL("sec-websocket-key"));
    zend_string *accept = king_server_websocket_compute_accept(Z_STR_P(key));
    p->out = strpprintf(0, "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
        ZSTR_VAL(accept));
    zend_string_release(accept);
    p->dirty = true;
    s->source->websocket = true;
}

static bool king_tcp_ws_flush(king_tcp_peer *p)
{
    king_server_http3_lsquic_stream_state_t *s = p->streams[0];
    zend_string *data = p->next_request;
    ssize_t n = send(s->source->fd, ZSTR_VAL(data) + p->ws_sent, ZSTR_LEN(data) - p->ws_sent,
#ifdef MSG_NOSIGNAL
        MSG_NOSIGNAL
#else
        0
#endif
    );
    if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
    if (!n) return false;
    p->ws_sent += n;
    s->tcp_deadline = king_server_http3_now_ms() + 60000;
    if (p->ws_sent == ZSTR_LEN(data)) {
        zend_string_release(data);
        p->next_request = NULL;
        p->ws_sent = 0;
        p->dirty = true;
    }
    return true;
}
