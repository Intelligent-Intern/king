/* http_parser owns framing (including chunked transfer). Keep one dispatched
 * request per connection. Resume pipelined input in order after the reply. */
static bool king_tcp_h1_store(king_tcp_peer *p)
{
    if (!p->field.s) return true;
    smart_str_0(&p->field);
    smart_str_0(&p->value);
    king_server_http3_request_state_t *r = p->streams[0]->request;
    zend_string *key = p->field.s;
    const char *value = p->value.s ? ZSTR_VAL(p->value.s) : "";
    size_t n = p->value.s ? ZSTR_LEN(p->value.s) : 0;
    if (!king_http3_header_budget_consume(&r->header_budget_bytes, 32768, ZSTR_LEN(key), n)) return false;
    if (zend_string_equals_literal_ci(key, "host")) {
        if (r->authority) return false;
        r->authority = zend_string_init(value, n, 0);
    }
    king_server_http3_add_header_value(&r->headers, ZSTR_VAL(key), ZSTR_LEN(key), value, n);
    smart_str_free(&p->field);
    smart_str_free(&p->value);
    p->in_value = false;
    return true;
}

static int king_tcp_h1_url(http_parser *parser, const char *str, size_t n)
{
    king_tcp_peer *p = parser->data;
    if (smart_str_get_len(&p->url) + n > 8192) return -1;
    smart_str_appendl(&p->url, str, n);
    return 0;
}

static int king_tcp_h1_field(http_parser *parser, const char *str, size_t n)
{
    king_tcp_peer *p = parser->data;
    if (p->headers_done || (p->in_value && !king_tcp_h1_store(p)) ||
        smart_str_get_len(&p->field) + n > 32768) return -1;
    smart_str_appendl(&p->field, str, n);
    return 0;
}

static int king_tcp_h1_value(http_parser *parser, const char *str, size_t n)
{
    king_tcp_peer *p = parser->data;
    if (smart_str_get_len(&p->value) + n > 32768) return -1;
    smart_str_appendl(&p->value, str, n);
    p->in_value = true;
    return 0;
}

static int king_tcp_h1_headers(http_parser *parser)
{
    king_tcp_peer *p = parser->data;
    if (parser->http_major != 1 || parser->http_minor != 1 || !king_tcp_h1_store(p) ||
        !p->url.s) return -1;
    king_server_http3_request_state_t *r = p->streams[0]->request;
    if (!r->authority) return -1;
    if (parser->upgrade) {
        if (!king_tcp_ws_request(parser, r)) return -1;
        p->ws_requested = true;
    }
    smart_str_0(&p->url);
    r->path = smart_str_extract(&p->url);
    const char *method = http_method_str(parser->method);
    r->method = zend_string_init(method, strlen(method), 0);
    p->headers_done = true;
    p->keepalive = !p->ws_requested && http_should_keep_alive(parser);
    zval *expect = zend_hash_str_find(Z_ARRVAL(r->headers), ZEND_STRL("expect"));
    bool oversized = parser->content_length != UINT64_MAX &&
        parser->content_length > king_tcp_body_limit(p->server);
    if (!oversized && expect && Z_TYPE_P(expect) == IS_STRING &&
            zend_string_equals_literal_ci(Z_STR_P(expect), "100-continue")) {
        p->send_continue = true;
    } else if (oversized || expect) {
        p->keepalive = false;
        p->streams[0]->complete = true;
        king_http3_status_response(p->streams[0], oversized ? 413 : 417);
        http_parser_pause(parser, 1);
    }
    return 0;
}

static int king_tcp_h1_body(http_parser *parser, const char *buf, size_t n)
{
    king_tcp_peer *p = parser->data;
    return king_tcp_append_body(p->streams[0], buf, n) ? 0 : -1;
}

static int king_tcp_h1_done(http_parser *parser)
{
    king_tcp_peer *p = parser->data;
    king_tcp_complete(p->streams[0]);
    http_parser_pause(parser, 1);
    return 0;
}

static bool king_tcp_h1_input(king_tcp_peer *p, const unsigned char *buf, size_t n)
{
    static const http_parser_settings settings = {
        .on_url = king_tcp_h1_url, .on_header_field = king_tcp_h1_field,
        .on_header_value = king_tcp_h1_value, .on_headers_complete = king_tcp_h1_headers,
        .on_body = king_tcp_h1_body, .on_message_complete = king_tcp_h1_done
    };
    if (p->streams[0]->complete) return true;
    size_t used = http_parser_execute(&p->parser, &settings, (const char *)buf, n);
    if (p->streams[0]->complete && HTTP_PARSER_ERRNO(&p->parser) == HPE_PAUSED) {
        if ((p->keepalive || p->ws_requested) && used < n) p->next_request = zend_string_init((const char *)buf + used, n - used, 0);
        return true;
    }
    return used == n && HTTP_PARSER_ERRNO(&p->parser) == HPE_OK;
}

static bool king_tcp_h1_next(king_tcp_peer *p)
{
    king_server_http3_free_stream_state(p->streams[0]);
    p->streams[0] = NULL;
    p->source_slots = 0;
    if (!king_tcp_new_stream(p, 1)) return false;
    http_parser_init(&p->parser, HTTP_REQUEST);
    p->parser.data = p;
    p->headers_done = p->in_value = p->keepalive = false;
    if (!p->next_request) return true;
    zend_string *bytes = p->next_request;
    p->next_request = NULL;
    bool ok = king_tcp_h1_input(p, (const unsigned char *)ZSTR_VAL(bytes), ZSTR_LEN(bytes));
    zend_string_release(bytes);
    return ok;
}

static void king_tcp_h1_reply(king_server_http3_lsquic_stream_state_t *s, int status,
                              zval *headers, zval *body, size_t len, bool head, bool entity)
{
    king_tcp_peer *p = s->tcp_peer;
    smart_str out = {0};
    smart_str_append_printf(&out, "HTTP/1.1 %d \r\n", status);
    if (!p->keepalive) smart_str_appends(&out, "Connection: close\r\n");
    if (entity && s->source && !s->source->bounded)
        smart_str_appends(&out, "Transfer-Encoding: chunked\r\n");
    else if (entity || status == 205) smart_str_append_printf(&out, "Content-Length: %zu\r\n", len);
    if (p->server->advertise)
        smart_str_append_printf(&out, "Alt-Svc: h3=\":%d\"; ma=86400\r\n", p->server->port);
    if (headers) {
        zend_string *key;
        zval *val;
        ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(headers), key, val) {
            if (!king_tcp_response_header_allowed(key)) continue;
            for (uint32_t i = 0; i < king_field_count(val); ++i) {
                smart_str_append(&out, key);
                smart_str_appends(&out, ": ");
                smart_str_append(&out, Z_STR_P(king_field_at(val, i)));
                smart_str_appends(&out, "\r\n");
            }
        } ZEND_HASH_FOREACH_END();
    }
    smart_str_appends(&out, "\r\n");
    if (len && !head && !s->source) smart_str_append(&out, Z_STR_P(body));
    p->out = smart_str_extract(&out);
}
