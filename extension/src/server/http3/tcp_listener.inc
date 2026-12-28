/* TCP and QUIC share the listener's admitted streams, ready queues and worker
 * slots. Each TCP peer owns one bounded TLS BIO pair and its protocol state. */
#ifdef KING_SERVER_NGHTTP2
#include <nghttp2/nghttp2.h>
#endif
#ifdef KING_SERVER_HTTP_PARSER
#include <http_parser.h>
#endif
#define KING_TCP_PEERS 64
#define KING_TCP_RECORD 16384

#include <arpa/inet.h>
#include <openssl/x509v3.h>
typedef struct king_tcp_server king_tcp_server;
typedef struct { zend_string *name; SSL_CTX *ctx; } king_tcp_host;
typedef struct king_tcp_peer {
    king_tcp_server *server;
    struct king_http3_connection queue;
    uint64_t source_slots;
    king_server_http3_lsquic_stream_state_t *streams[KING_HTTP3_MAX_STREAMS_PER_CONNECTION];
    SSL *ssl;
    BIO *net;
    char address[INET6_ADDRSTRLEN];
    int fd;
    bool handshake, h2, dirty, failed, closing;
    int64_t deadline, next_stream_deadline;
    unsigned char wire[KING_TCP_RECORD];
    size_t wire_len, wire_offset;
    zend_string *out;
    size_t sent;
#ifdef KING_SERVER_NGHTTP2
    nghttp2_session *session;
#endif
#ifdef KING_SERVER_HTTP_PARSER
    http_parser parser;
    smart_str field, value, url;
    bool in_value, headers_done, keepalive, send_continue;
    bool ws_requested;
    size_t ws_sent;
    zend_string *next_request;
#endif
} king_tcp_peer;

struct king_tcp_server {
    int fd;
    int port;
    bool h1, h2, advertise;
    zend_string *name, *body_dir;
    SSL_CTX *ctx;
    king_tcp_host *hosts;
    unsigned host_count;
    king_server_http3_runtime_t *runtime;
    king_tcp_peer *peers[KING_TCP_PEERS];
};

static const char *king_tcp_protocol(king_tcp_peer *p)
{
    return p->h2 ? "http/2" : "http/1.1";
}

static king_server_http3_lsquic_stream_state_t *king_tcp_new_stream(king_tcp_peer *p, int32_t id)
{
    king_server_http3_runtime_t *runtime = p->server->runtime;
    if (runtime->active_streams >= KING_HTTP3_MAX_ACTIVE_STREAMS) return NULL;
    for (unsigned i = 0; i < KING_HTTP3_MAX_STREAMS_PER_CONNECTION; i++) {
        if (p->streams[i]) continue;
        king_server_http3_lsquic_stream_state_t *s = ecalloc(1, sizeof(*s));
        s->runtime = runtime;
        s->connection = &p->queue;
        s->tcp_peer = p;
        s->tcp_slot = i;
        s->tcp_deadline = king_server_http3_now_ms() + KING_SERVER_REQUEST_READ_TIMEOUT_MS;
        if (!p->next_stream_deadline) p->next_stream_deadline = s->tcp_deadline;
        s->request = &s->owned_request;
        s->response = &s->owned_response;
        king_server_http3_request_state_init(s->request);
        s->request->stream_id = id;
        p->streams[i] = s;
        runtime->active_streams++;
        p->queue.active_streams++;
        return s;
    }
    return NULL;
}

#include "tcp_upload.inc"
#include "tcp_source.inc"

static void king_tcp_complete(king_server_http3_lsquic_stream_state_t *s)
{
    king_tcp_server *server = s->tcp_peer->server;
    if (s->complete) return;
    s->complete = true;
    if (s->body_file) {
        int fd = s->body_fd;
        s->body_fd = -1;
        if (close(fd)) { king_http3_status_response(s, 503); return; }
    }
    zend_string *a = s->request->authority;
    const char *name = server->host_count
        ? SSL_get_servername(s->tcp_peer->ssl, TLSEXT_NAMETYPE_host_name) : ZSTR_VAL(server->name);
    if (!name) { king_http3_status_response(s, 421); return; }
    zend_string *hostport = strpprintf(0, "%s:%d", name, server->port);
    size_t name_len = strlen(name);
    bool match = a && (zend_string_equals_ci(a, hostport) ||
        (ZSTR_LEN(a) == name_len && !zend_binary_strcasecmp(ZSTR_VAL(a), name_len, name, name_len)));
    zend_string_release(hostport);
    if (!match) king_http3_status_response(s, 421);
    else if (!s->request->method || !s->request->path || !ZSTR_LEN(s->request->path) ||
             ZSTR_VAL(s->request->path)[0] != '/') king_http3_status_response(s, 400);
    else king_http3_queue_stream(s);
}

static bool king_tcp_response_header_allowed(zend_string *k)
{
    const char *excluded[] = {"connection", "transfer-encoding", "keep-alive", "proxy-connection",
                              "upgrade", "te", "trailer", "content-length", "alt-svc"};
    for (unsigned i = 0; i < sizeof(excluded)/sizeof(*excluded); i++)
        if (!strcasecmp(ZSTR_VAL(k), excluded[i])) return false;
    return true;
}

#ifdef KING_SERVER_NGHTTP2
#include "tcp_http2.inc"
#endif
#ifdef KING_SERVER_HTTP_PARSER
#include "tcp_websocket.inc"
#include "tcp_http1.inc"
#endif

static void king_tcp_reply(king_server_http3_lsquic_stream_state_t *s, zval *reply)
{
    king_tcp_peer *p = s->tcp_peer;
    zval *v = zend_hash_str_find(Z_ARRVAL_P(reply), ZEND_STRL("status"));
    int status = v ? (int)Z_LVAL_P(v) : 200;
    zval *body = zend_hash_str_find(Z_ARRVAL_P(reply), ZEND_STRL("body"));
    zval *headers = zend_hash_str_find(Z_ARRVAL_P(reply), ZEND_STRL("headers"));
    bool head = s->request->method && zend_string_equals_literal(s->request->method, "HEAD");
    bool entity = status != 204 && status != 304 && status != 205;
    size_t length = entity && body ? Z_STRLEN_P(body) : 0;
    if (s->source) {
        length = entity ? s->source->remaining : 0;
        if (head || !entity) s->source->eof = true;
    }
    p->dirty = true;
    if (p->h2) {
#ifdef KING_SERVER_NGHTTP2
        if (!king_tcp_h2_reply(s, status, headers, body, length, head, entity)) p->failed = true;
#endif
    } else {
#ifdef KING_SERVER_HTTP_PARSER
        king_tcp_h1_reply(s, status, headers, body, length, head, entity);
#endif
    }
}

static int king_tcp_alpn(SSL *ssl, const unsigned char **out, unsigned char *len,
    const unsigned char *in, unsigned int size, void *arg)
{
    king_tcp_server *server = arg;
    static const unsigned char both[] = "\x02h2\x08http/1.1";
    const unsigned char *protocols = server->h2 ? both : both + 3;
    unsigned plen = (server->h2 ? 3 : 0) + (server->h1 ? 9 : 0);
    return SSL_select_next_proto((unsigned char **)out, len, protocols, plen, in, size)
        == OPENSSL_NPN_NEGOTIATED ? SSL_TLSEXT_ERR_OK : SSL_TLSEXT_ERR_ALERT_FATAL;
}

static void king_tcp_drop(king_tcp_peer *p)
{
#ifdef KING_SERVER_NGHTTP2
    nghttp2_session_del(p->session);
#endif
    for (unsigned i = 0; i < KING_HTTP3_MAX_STREAMS_PER_CONNECTION; i++)
        if (p->streams[i]) king_server_http3_free_stream_state(p->streams[i]);
#ifdef KING_SERVER_HTTP_PARSER
    smart_str_free(&p->field);
    smart_str_free(&p->value);
    smart_str_free(&p->url);
    if (p->next_request) zend_string_release(p->next_request);
#endif
    if (p->out) zend_string_release(p->out);
    SSL_free(p->ssl);
    BIO_free(p->net);
    king_listener_forget(&p->server->runtime->readiness, p->fd);
    close(p->fd);
    efree(p);
}

static void king_tcp_release_hosts(king_tcp_server *s)
{
    for (unsigned i = 0; i < s->host_count; ++i) {
        zend_string_release(s->hosts[i].name);
        if (s->hosts[i].ctx != s->ctx) SSL_CTX_free(s->hosts[i].ctx);
    }
    if (s->hosts) efree(s->hosts);
    SSL_CTX_free(s->ctx);
}

static void king_tcp_destroy(king_tcp_server *s)
{
    if (!s) return;
    for (unsigned i = 0; i < KING_TCP_PEERS; i++)
        if (s->peers[i]) king_tcp_drop(s->peers[i]);
    if (s->fd >= 0) close(s->fd);
    king_tcp_release_hosts(s);
    if (s->body_dir) zend_string_release(s->body_dir);
    zend_string_release(s->name);
    efree(s);
}

#include "tcp_vhosts.inc"

static bool king_tcp_open(king_server_http3_runtime_t *rt, const king_server_http3_options_t *o,
                          zend_string *name, int port, HashTable *hosts, zend_string *body_dir)
{
    if (!o->enable_tcp || (o->enable_h2 && !o->allow_h2)) {
        king_set_error("TCP fallback conflicts with disabled TCP or HTTP/2.");
        return false;
    }
#ifndef KING_SERVER_NGHTTP2
    if (o->enable_h2) { king_set_error("HTTP/2 fallback requires a King build with libnghttp2."); return false; }
#endif
#ifndef KING_SERVER_HTTP_PARSER
    if (o->enable_h1) { king_set_error("HTTP/1.1 fallback requires a King build with libhttp_parser."); return false; }
#endif
    char directory[MAXPATHLEN];
    struct stat info;
    if (body_dir && (!ZSTR_LEN(body_dir) || php_check_open_basedir(ZSTR_VAL(body_dir)) ||
            !VCWD_REALPATH(ZSTR_VAL(body_dir), directory) || stat(directory, &info) ||
            !S_ISDIR(info.st_mode) || info.st_uid != geteuid() || (info.st_mode & 0077) ||
            access(directory, W_OK | X_OK))) {
        king_set_error("TCP uploads require a private writable directory owned by the listener.");
        return false;
    }
    king_tcp_server *s = ecalloc(1, sizeof(*s));
    s->name = zend_string_copy(name);
    if (body_dir) s->body_dir = zend_string_init(directory, strlen(directory), 0);
    s->port = port;
    s->h1 = o->enable_h1;
    s->h2 = o->enable_h2;
    s->advertise = o->advertise_h3;
    s->runtime = rt;
    int type = SOCK_STREAM;
#ifdef SOCK_CLOEXEC
    type |= SOCK_CLOEXEC;
#endif
    s->fd = socket(rt->local_addr.ss_family, type, IPPROTO_TCP);
    int reuse = 1;
    if (s->fd < 0 || fcntl(s->fd, F_SETFD, FD_CLOEXEC) < 0 ||
        king_server_http3_make_socket_nonblocking(s->fd) != SUCCESS ||
        setsockopt(s->fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) ||
        bind(s->fd, (struct sockaddr *)&rt->local_addr, rt->local_addr_len) || listen(s->fd, 128)) {
        king_server_local_set_errorf("Cannot open the native TCP listener (errno %d).", errno);
        king_tcp_destroy(s);
        return false;
    }
    s->ctx = king_server_http3_lsquic_create_ssl_ctx(o, "King TCP");
    if (!s->ctx) { king_tcp_destroy(s); return false; }
    SSL_CTX_set_alpn_select_cb(s->ctx, king_tcp_alpn, s);
    if (!king_tcp_configure_hosts(s, o, hosts)) { king_tcp_destroy(s); return false; }
    rt->tcp = s;
    return true;
}

static bool king_tcp_accept_peer(king_tcp_server *s)
{
    unsigned slot = 0;
    while (slot < KING_TCP_PEERS && s->peers[slot]) slot++;
    struct sockaddr_storage remote = {0};
    socklen_t remote_len = sizeof(remote);
#if defined(__linux__) && defined(SOCK_CLOEXEC) && defined(SOCK_NONBLOCK)
    int fd = accept4(s->fd, (struct sockaddr *)&remote, &remote_len, SOCK_CLOEXEC | SOCK_NONBLOCK);
#else
    int fd = accept(s->fd, (struct sockaddr *)&remote, &remote_len);
    if (fd >= 0 && (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 ||
            king_server_http3_make_socket_nonblocking(fd) != SUCCESS)) {
        close(fd);
        return true;
    }
#endif
    if (fd < 0) return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED;
    if (slot == KING_TCP_PEERS) { close(fd); return true; }
    /* HEADERS and DATA can occupy separate TLS records. Waiting for a
     * delayed ACK before sending the second record stalls a complete reply. */
    int one = 1;
    if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)) != 0) {
        close(fd);
        return true;
    }
#if !defined(MSG_NOSIGNAL) && defined(SO_NOSIGPIPE)
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one))) { close(fd); return false; }
#elif !defined(MSG_NOSIGNAL)
    close(fd);
    return false;
#endif
    king_tcp_peer *p = ecalloc(1, sizeof(*p));
    p->fd = fd;
    p->server = s;
    const void *addr = remote.ss_family == AF_INET
        ? (const void *)&((struct sockaddr_in *)&remote)->sin_addr
        : (const void *)&((struct sockaddr_in6 *)&remote)->sin6_addr;
    if (!inet_ntop(remote.ss_family, addr, p->address, sizeof(p->address))) {
        close(fd); efree(p); return true;
    }
    TAILQ_INIT(&p->queue.ready_streams);
    BIO *tls = NULL;
    p->ssl = SSL_new(s->ctx);
    if (!p->ssl || !BIO_new_bio_pair(&tls, 32768, &p->net, 32768)) { king_tcp_drop(p); return true; }
    SSL_set_bio(p->ssl, tls, tls);
    SSL_set_accept_state(p->ssl);
    p->deadline = king_server_http3_now_ms() + 10000;
    s->peers[slot] = p;
    return true;
}

static bool king_tcp_retry_ssl(SSL *ssl, int rc)
{
    int error = SSL_get_error(ssl, rc);
    return error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE;
}

static bool king_tcp_handshake(king_tcp_peer *p)
{
    int rc = SSL_accept(p->ssl);
    if (rc != 1) return king_tcp_retry_ssl(p->ssl, rc);
    const uint8_t *alpn;
    unsigned len;
    SSL_get0_alpn_selected(p->ssl, &alpn, &len);
    p->h2 = len == 2 && memcmp(alpn, "h2", 2) == 0;
    if (p->h2) {
#ifdef KING_SERVER_NGHTTP2
        if (!king_tcp_h2_start(p)) return false;
#else
        return false;
#endif
    } else {
#ifdef KING_SERVER_HTTP_PARSER
        if (!p->server->h1 || !king_tcp_new_stream(p, 1)) return false;
        http_parser_init(&p->parser, HTTP_REQUEST);
        p->parser.data = p;
#else
        return false;
#endif
    }
    p->handshake = true;
    p->deadline = king_server_http3_now_ms() + 60000;
    return true;
}

/* The TLS engine only writes to a bounded BIO, so the socket send can always
 * suppress SIGPIPE without changing the host PHP process's signal handlers. */
static bool king_tcp_drive(king_tcp_peer *p, short events)
{
    unsigned char buf[KING_TCP_RECORD];
    p->dirty = false;
    if (p->failed || (events & (POLLERR | POLLHUP | POLLNVAL))) return false;
    if (events & POLLIN) {
        size_t space = BIO_ctrl_get_write_guarantee(p->net);
        if (space) {
            ssize_t n = recv(p->fd, buf, MIN(space, sizeof(buf)), 0);
            if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) return false;
            if (n > 0 && BIO_write(p->net, buf, n) != n) return false;
        }
    }
    ERR_clear_error();
    if (!p->handshake && !king_tcp_handshake(p)) return false;
    if (p->handshake && !p->closing) {
        for (unsigned n = 0; n < 4; n++) {
            if (!p->h2 && p->streams[0]->complete) {
#ifdef KING_SERVER_HTTP_PARSER
                if (!p->streams[0]->source || !p->streams[0]->source->websocket || p->next_request) break;
#else
                break;
#endif
            }
            ERR_clear_error();
            int len = SSL_read(p->ssl, buf, sizeof(buf));
            if (len <= 0) { if (!king_tcp_retry_ssl(p->ssl, len)) return false; break; }
            p->deadline = king_server_http3_now_ms() + 60000;
            if (p->h2) {
#ifdef KING_SERVER_NGHTTP2
                if (nghttp2_session_mem_recv(p->session, buf, len) != len) return false;
#endif
            } else {
#ifdef KING_SERVER_HTTP_PARSER
                if (p->streams[0]->source && p->streams[0]->source->websocket)
                    p->next_request = zend_string_init((const char *)buf, len, 0);
                else if (!king_tcp_h1_input(p, buf, len)) return false;
#endif
            }
            if (n == 3) p->dirty = true;
        }
#ifdef KING_SERVER_NGHTTP2
        if (!p->out && p->h2) {
            const uint8_t *data;
            ssize_t n = nghttp2_session_mem_send(p->session, &data);
            if (n < 0) return false;
            if (n > 0) p->out = zend_string_init((const char *)data, n, 0);
        }
#endif
#ifdef KING_SERVER_HTTP_PARSER
        if (p->send_continue) {
            static const char interim[] = "HTTP/1.1 100 Continue\r\n\r\n";
            ERR_clear_error();
            int n = SSL_write(p->ssl, interim, sizeof(interim) - 1);
            if (n <= 0 && !king_tcp_retry_ssl(p->ssl, n)) return false;
            if (n > 0) {
                if ((size_t)n != sizeof(interim) - 1) return false;
                p->send_continue = false;
                p->dirty = true;
            }
        } else
#endif
        if (p->out) {
            size_t left = ZSTR_LEN(p->out) - p->sent;
            ERR_clear_error();
            int n = SSL_write(p->ssl, ZSTR_VAL(p->out) + p->sent, MIN(left, sizeof(buf)));
            if (n <= 0 && !king_tcp_retry_ssl(p->ssl, n)) return false;
            if (n > 0) {
                p->deadline = king_server_http3_now_ms() + 60000;
                p->sent += n;
                p->dirty = true;
                if (p->sent == ZSTR_LEN(p->out)) {
                    zend_string_release(p->out);
                    p->out = NULL;
                    p->sent = 0;
                    if (!p->h2) {
#ifdef KING_SERVER_HTTP_PARSER
                        if (p->streams[0]->source && !p->streams[0]->source->eof) {
                            /* The next source read is enabled after TLS consumes this record. */
                        } else if (!p->keepalive) { SSL_shutdown(p->ssl); p->closing = true; }
                        else if (!king_tcp_h1_next(p)) return false;
#endif
                    }
                }
            }
        }
    }
    if (!p->wire_len && BIO_ctrl_pending(p->net)) {
        int n = BIO_read(p->net, p->wire, sizeof(p->wire));
        if (n <= 0) return false;
        p->wire_len = n;
        p->wire_offset = 0;
    }
    if (p->wire_len) {
#ifdef MSG_NOSIGNAL
        const int flags = MSG_NOSIGNAL;
#else
        const int flags = 0;
#endif
        ssize_t n = send(p->fd, p->wire + p->wire_offset, p->wire_len - p->wire_offset, flags);
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
        if (n > 0 && (p->wire_offset += n) == p->wire_len) {
            p->wire_len = 0;
            p->dirty = true;
        }
    }
    return !p->closing || p->wire_len || BIO_ctrl_pending(p->net);
}

/* A stream only needs a separate descriptor when it relays a worker
 * source. Walk those slots in the same order during collection and dispatch. */
_Static_assert(KING_HTTP3_MAX_STREAMS_PER_CONNECTION <= 64, "source mask capacity");

static unsigned king_tcp_pollfds(king_tcp_server *s, struct pollfd *fds, zend_long *wait)
{
    fds[0] = (struct pollfd){.fd = s->fd, .events = POLLIN};
    int64_t now = king_server_http3_now_ms();
    unsigned count = 1;
    for (unsigned i = 0; i < KING_TCP_PEERS; i++) {
        king_tcp_peer *p = s->peers[i];
        if (!p) continue;
        short events = BIO_ctrl_get_write_guarantee(p->net) ? POLLIN : 0;
        if (p->wire_len || BIO_ctrl_pending(p->net)) events |= POLLOUT;
        fds[count++] = (struct pollfd){.fd = p->fd, .events = events};
        for (uint64_t mask = p->source_slots; mask; mask &= mask - 1) {
            unsigned j = (unsigned)__builtin_ctzll(mask);
            king_server_http3_lsquic_stream_state_t *stream = p->streams[j];
            if (stream && stream->source) {
                short wanted = king_tcp_source_wants_read(stream) ? POLLIN : 0;
#ifdef KING_SERVER_HTTP_PARSER
                if (stream->source->websocket && p->next_request) wanted |= POLLOUT;
#endif
                if (!wanted) continue;
                /* Regular files are always readable and cannot join epoll.
                 * Keep one bounded read per tick, without a synthetic fd. */
                if (stream->source->regular_file) *wait = 0;
                else fds[count++] = (struct pollfd){.fd = stream->source->fd, .events = wanted};
            }
        }
        int64_t expiry = p->next_stream_deadline ? MIN(p->deadline, p->next_stream_deadline) : p->deadline;
        *wait = MIN(*wait, p->dirty ? 0 : MAX(0, expiry - now));
    }
    return count;
}

static bool king_tcp_service(king_tcp_server *s, struct pollfd *fds)
{
    unsigned count = 1;
    int64_t now = king_server_http3_now_ms();
    for (unsigned i = 0; i < KING_TCP_PEERS; i++) {
        king_tcp_peer *p = s->peers[i];
        if (!p) continue;
        short events = fds[count++].revents;
        for (uint64_t mask = p->source_slots; mask; mask &= mask - 1) {
            unsigned j = (unsigned)__builtin_ctzll(mask);
            king_server_http3_lsquic_stream_state_t *stream = p->streams[j];
            if (!stream || !stream->source) continue;
            bool read_source = king_tcp_source_wants_read(stream);
            bool write_source = false;
#ifdef KING_SERVER_HTTP_PARSER
            write_source = stream->source->websocket && p->next_request;
#endif
            if (!read_source && !write_source) continue;
            short ready = stream->source->regular_file ? POLLIN : fds[count++].revents;
#ifdef KING_SERVER_HTTP_PARSER
            if (write_source && (ready & POLLOUT) && !king_tcp_ws_flush(p)) p->failed = true;
#endif
            if (ready & (POLLERR | POLLNVAL)) p->failed = true;
            if (read_source && (ready & (POLLIN | POLLHUP)) && !king_tcp_source_ready(stream)) p->failed = true;
            if (!read_source && (ready & POLLHUP)) p->failed = true;
        }
        if (p->next_stream_deadline && now >= p->next_stream_deadline) {
            /* The previously oldest stream may already be gone. Scanning
             * only at expiry keeps this work off the normal packet path. */
            p->next_stream_deadline = 0;
            for (unsigned j = 0; j < KING_HTTP3_MAX_STREAMS_PER_CONNECTION; j++) {
                if (!p->streams[j]) continue;
                int64_t end = p->streams[j]->tcp_deadline;
                if (now >= end) { p->failed = true; break; }
                if (!p->next_stream_deadline || end < p->next_stream_deadline) p->next_stream_deadline = end;
            }
        }
        if (p->failed || now >= p->deadline || ((events || p->dirty) && !king_tcp_drive(p, events))) {
            king_tcp_drop(p);
            s->peers[i] = NULL;
        }
    }
    if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) return false;
    if (fds[0].revents & POLLIN) return king_tcp_accept_peer(s);
    return true;
}
