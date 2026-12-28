/* Spilling is opt-in. The worker receives a path valid for this request only.
 * Charge the whole file, including the prefix previously held in memory. */
#define KING_TCP_UPLOAD_LIMIT (128u * 1024u * 1024u)
#define KING_TCP_SPOOL_BUDGET (512u * 1024u * 1024u)

static size_t king_tcp_body_limit(king_tcp_server *server)
{
    return server->body_dir ? KING_TCP_UPLOAD_LIMIT : KING_SERVER_HTTP3_MAX_REQUEST_BODY_BYTES;
}

static bool king_tcp_spool_write(king_server_http3_lsquic_stream_state_t *s, const char *buf, size_t n)
{
    while (n) {
        ssize_t written = write(s->body_fd, buf, n);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        s->spooled_bytes += written;
        s->runtime->spooled_request_bytes += written;
        buf += written;
        n -= written;
    }
    return true;
}

static bool king_tcp_append_body(king_server_http3_lsquic_stream_state_t *s, const void *buf, size_t n)
{
    if (!s || s->complete) return false;
    king_tcp_server *server = s->tcp_peer->server;
    size_t memory = s->request->body_bytes;
    if (n > king_tcp_body_limit(server) - memory - s->spooled_bytes) return false;
    if (!s->body_file && n <= KING_SERVER_HTTP3_MAX_REQUEST_BODY_BYTES - memory &&
            n <= KING_HTTP3_REQUEST_BODY_BUDGET - s->runtime->buffered_request_bytes) {
        s->request->body_bytes += n;
        s->runtime->buffered_request_bytes += n;
        smart_str_appendl(&s->request->body, buf, n);
        return true;
    }
    if (!server->body_dir ||
            n + memory > KING_TCP_SPOOL_BUDGET - s->runtime->spooled_request_bytes) return false;
    if (!s->body_file) {
        zend_string *path = strpprintf(0, "%s/king-body-XXXXXX", ZSTR_VAL(server->body_dir));
#if defined(__linux__) && defined(O_CLOEXEC)
        int fd = mkostemp(ZSTR_VAL(path), O_CLOEXEC);
#else
        int fd = mkstemp(ZSTR_VAL(path));
#endif
        if (fd < 0) { zend_string_release(path); return false; }
        s->body_fd = fd;
        s->body_file = path;
        if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 ||
            (memory && !king_tcp_spool_write(s, ZSTR_VAL(s->request->body.s), memory))) return false;
        smart_str_free(&s->request->body);
        s->runtime->buffered_request_bytes -= memory;
        s->request->body_bytes = 0;
    }
    return king_tcp_spool_write(s, buf, n);
}
