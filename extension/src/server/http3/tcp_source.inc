/* Worker-owned files and connected plaintext sockets cross the local Unix
 * socket with SCM_RIGHTS. One bounded read per ready source. Never reopen a
 * worker-provided path, and never wait for a client inside a PHP worker. */
static bool king_tcp_attach_source(king_server_http3_lsquic_stream_state_t *s, int fd, uint32_t raw_length)
{
    struct stat st;
    if (fstat(fd, &st)) return false;
    size_t remaining = 0;
    if (S_ISREG(st.st_mode)) {
        off_t pos = lseek(fd, 0, SEEK_CUR);
        if (pos < 0 || pos > st.st_size || (uintmax_t)(st.st_size - pos) > SIZE_MAX) return false;
        remaining = (size_t)(st.st_size - pos);
        if (raw_length != UINT32_MAX) {
            if (raw_length > remaining) return false;
            remaining = raw_length;
        }
    } else {
        int type;
        socklen_t len = sizeof(type);
        if (!S_ISSOCK(st.st_mode) || getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &len) ||
                type != SOCK_STREAM || king_server_http3_make_socket_nonblocking(fd) != SUCCESS) return false;
    }
    king_tcp_source *src = ecalloc(1, sizeof(*src));
    src->regular_file = S_ISREG(st.st_mode);
    src->bounded = src->regular_file || raw_length != UINT32_MAX;
    if (!src->regular_file && src->bounded) remaining = raw_length;
    src->remaining = remaining;
    src->eof = src->bounded && !remaining;
    src->fd = fd;
    s->source = src;
    s->tcp_peer->source_slots |= UINT64_C(1) << s->tcp_slot;
    s->tcp_deadline = king_server_http3_now_ms() + 60000;
    return true;
}

static bool king_tcp_source_wants_read(king_server_http3_lsquic_stream_state_t *s)
{
    king_tcp_source *src = s->source;
    return src && !src->eof && src->used == 0 && (s->tcp_peer->h2 || !s->tcp_peer->out);
}

static bool king_tcp_source_ready(king_server_http3_lsquic_stream_state_t *s)
{
    king_tcp_source *src = s->source;
    king_tcp_peer *p = s->tcp_peer;
    size_t limit = src->bounded ? MIN(src->remaining, sizeof(src->data)) : sizeof(src->data);
    ssize_t n = read(src->fd, src->data, limit);
    if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
    if (src->bounded) {
        if (!n) return false;
        src->remaining -= n;
        src->eof = !src->remaining;
    } else src->eof = n == 0;
    s->tcp_deadline = king_server_http3_now_ms() + 60000;
    p->dirty = true;
    if (p->h2) {
#ifdef KING_SERVER_NGHTTP2
        src->used = (size_t)n;
        src->offset = 0;
        if (src->deferred && nghttp2_session_resume_data(p->session, (int32_t)s->request->stream_id))
            return false;
        src->deferred = false;
#endif
    } else if (src->websocket) {
        if (n) p->out = zend_string_init((const char *)src->data, n, 0);
        else { SSL_shutdown(p->ssl); p->closing = true; }
    } else if (src->bounded) {
        p->out = zend_string_init((const char *)src->data, n, 0);
    } else {
        smart_str chunk = {0};
        smart_str_append_printf(&chunk, "%zx\r\n", (size_t)n);
        smart_str_appendl(&chunk, (const char *)src->data, n);
        smart_str_appends(&chunk, "\r\n");
        p->out = smart_str_extract(&chunk);
    }
    return true;
}
