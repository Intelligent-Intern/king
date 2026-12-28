/* nghttp2 performs HPACK, stream state transitions and flow control. */
static int king_tcp_h2_begin(nghttp2_session *session, const nghttp2_frame *frame, void *arg)
{
    king_tcp_peer *p = arg;
    if (frame->headers.cat != NGHTTP2_HCAT_REQUEST) return NGHTTP2_ERR_TEMPORAL_CALLBACK_FAILURE;
    int32_t id = frame->hd.stream_id;
    king_server_http3_lsquic_stream_state_t *s = king_tcp_new_stream(p, id);
    if (!s) return NGHTTP2_ERR_TEMPORAL_CALLBACK_FAILURE;
    return nghttp2_session_set_stream_user_data(session, id, s) ? NGHTTP2_ERR_CALLBACK_FAILURE : 0;
}

static int king_tcp_h2_header(nghttp2_session *session, const nghttp2_frame *frame, const uint8_t *key,
                              size_t kn, const uint8_t *val, size_t vn, uint8_t flags, void *arg)
{
    king_server_http3_lsquic_stream_state_t *s = nghttp2_session_get_stream_user_data(session, frame->hd.stream_id);
    if (!s || s->complete) return NGHTTP2_ERR_TEMPORAL_CALLBACK_FAILURE;
    king_server_http3_request_header_context_t ctx = {.state = s->request, .function_name = "King HTTP/2"};
    return king_server_http3_collect_request_header((uint8_t *)key, kn, (uint8_t *)val, vn, &ctx)
        ? NGHTTP2_ERR_TEMPORAL_CALLBACK_FAILURE : 0;
}

static int king_tcp_h2_data(nghttp2_session *session, uint8_t flags, int32_t id,
                            const uint8_t *data, size_t n, void *arg)
{
    king_server_http3_lsquic_stream_state_t *s = nghttp2_session_get_stream_user_data(session, id);
    if (s && !king_tcp_append_body(s, data, n)) {
        s->complete = true;
        return nghttp2_submit_rst_stream(session, NGHTTP2_FLAG_NONE, id, NGHTTP2_CANCEL);
    }
    return 0;
}

static int king_tcp_h2_frame(nghttp2_session *session, const nghttp2_frame *frame, void *arg)
{
    if ((frame->hd.type == NGHTTP2_DATA || frame->hd.type == NGHTTP2_HEADERS) &&
        (frame->hd.flags & NGHTTP2_FLAG_END_STREAM)) {
        king_server_http3_lsquic_stream_state_t *s = nghttp2_session_get_stream_user_data(session, frame->hd.stream_id);
        if (s && !s->complete) {
            if (!s->request->scheme || !zend_string_equals_literal(s->request->scheme, "https")) {
                s->complete = true;
                king_http3_status_response(s, 400);
            } else {
                if (!s->request->authority) {
                    zval *host = zend_hash_str_find(Z_ARRVAL(s->request->headers), ZEND_STRL("host"));
                    if (host && Z_TYPE_P(host) == IS_STRING) s->request->authority = zend_string_copy(Z_STR_P(host));
                }
                king_tcp_complete(s);
            }
        }
    }
    return 0;
}

static int king_tcp_h2_close(nghttp2_session *session, int32_t id, uint32_t reason, void *arg)
{
    king_tcp_peer *p = arg;
    for (unsigned i = 0; i < KING_HTTP3_MAX_STREAMS_PER_CONNECTION; i++) {
        if (p->streams[i] && p->streams[i]->request->stream_id == (uint64_t)id) {
            king_server_http3_free_stream_state(p->streams[i]);
            p->streams[i] = NULL;
            p->source_slots &= ~(UINT64_C(1) << i);
            break;
        }
    }
    return 0;
}

static bool king_tcp_h2_start(king_tcp_peer *p)
{
    nghttp2_session_callbacks *cb;
    if (nghttp2_session_callbacks_new(&cb)) return false;
    nghttp2_session_callbacks_set_on_begin_headers_callback(cb, king_tcp_h2_begin);
    nghttp2_session_callbacks_set_on_header_callback(cb, king_tcp_h2_header);
    nghttp2_session_callbacks_set_on_frame_recv_callback(cb, king_tcp_h2_frame);
    nghttp2_session_callbacks_set_on_data_chunk_recv_callback(cb, king_tcp_h2_data);
    nghttp2_session_callbacks_set_on_stream_close_callback(cb, king_tcp_h2_close);
    int rc = nghttp2_session_server_new(&p->session, cb, p);
    nghttp2_session_callbacks_del(cb);
    if (rc) return false;
    nghttp2_settings_entry settings[] = {
        {NGHTTP2_SETTINGS_MAX_CONCURRENT_STREAMS, KING_HTTP3_MAX_STREAMS_PER_CONNECTION},
        {NGHTTP2_SETTINGS_MAX_HEADER_LIST_SIZE, KING_SERVER_HTTP3_MAX_HEADER_BYTES}
    };
    return nghttp2_submit_settings(p->session, NGHTTP2_FLAG_NONE, settings, 2) == 0;
}

static ssize_t king_tcp_h2_read(nghttp2_session *session, int32_t id, uint8_t *buf, size_t len,
                                uint32_t *flags, nghttp2_data_source *source, void *arg)
{
    king_server_http3_lsquic_stream_state_t *s = source->ptr;
    if (s->source) {
        king_tcp_source *src = s->source;
        if (!src->used && !src->eof) {
            src->deferred = true;
            return NGHTTP2_ERR_DEFERRED;
        }
        size_t n = MIN(len, src->used);
        memcpy(buf, src->data + src->offset, n);
        src->used -= n;
        src->offset += n;
        if (!src->used && src->eof) *flags |= NGHTTP2_DATA_FLAG_EOF;
        return n;
    }
    king_server_http3_response_state_t *r = s->response;
    size_t left = ZSTR_LEN(r->body) - r->body_offset;
    size_t n = MIN(len, left);
    memcpy(buf, ZSTR_VAL(r->body) + r->body_offset, n);
    r->body_offset += n;
    if (n == left) *flags |= NGHTTP2_DATA_FLAG_EOF;
    return n;
}

static nghttp2_nv king_tcp_nv(const char *k, size_t kn, const char *v, size_t vn)
{
    return (nghttp2_nv){.name = (uint8_t *)k, .namelen = kn, .value = (uint8_t *)v, .valuelen = vn};
}

static bool king_tcp_h2_reply(king_server_http3_lsquic_stream_state_t *s, int status,
                              zval *headers, zval *body, size_t len, bool head, bool entity)
{
    king_tcp_peer *p = s->tcp_peer;
    nghttp2_nv *fields = safe_emalloc(king_response_field_count(headers) + 3,
                                     sizeof(*fields), 0);
    char code[12], size[32], alt[48];
    unsigned n = 0;
    fields[n++] = king_tcp_nv(":status", 7, code, snprintf(code, sizeof(code), "%d", status));
    if ((entity && (!s->source || s->source->bounded)) || status == 205)
        fields[n++] = king_tcp_nv("content-length", 14, size, snprintf(size, sizeof(size), "%zu", len));
    if (p->server->advertise)
        fields[n++] = king_tcp_nv("alt-svc", 7, alt, snprintf(alt, sizeof(alt), "h3=\":%d\"; ma=86400", p->server->port));
    if (headers) {
        zend_string *key;
        zval *val;
        ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(headers), key, val) {
            if (!king_tcp_response_header_allowed(key)) continue;
            for (uint32_t i = 0; i < king_field_count(val); ++i) {
                zval *field = king_field_at(val, i);
                fields[n++] = king_tcp_nv(ZSTR_VAL(key), ZSTR_LEN(key), Z_STRVAL_P(field), Z_STRLEN_P(field));
            }
        } ZEND_HASH_FOREACH_END();
    }
    nghttp2_data_provider source = {.source.ptr = s, .read_callback = king_tcp_h2_read};
    bool send_body = !head && entity && (s->source ? !s->source->eof : len != 0);
    if (send_body && !s->source) s->response->body = zend_string_copy(Z_STR_P(body));
    int rc = nghttp2_submit_response(p->session, (int32_t)s->request->stream_id, fields, n, send_body ? &source : NULL);
    efree(fields);
    return rc == 0;
}
