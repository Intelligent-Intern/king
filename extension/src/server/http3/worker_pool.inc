/* Each private socket carries one request and one length-prefixed reply at a time.
 * The readiness byte also identifies this private protocol version. */
#define KING_HTTP3_WORKER_READY '3'
#define KING_HTTP3_MAX_WORKERS 16
#define KING_HTTP3_IPC_FD 3
#define KING_HTTP3_FRAME_LIMIT (2U * 1024 * 1024)
#define KING_HTTP3_WORKER_RESPONSES_BUDGET (16U * 1024 * 1024)
#define KING_HTTP3_IO_QUANTUM (64U * 1024)
#define KING_HTTP3_JOB_TIMEOUT_MS 30000

#ifdef MSG_NOSIGNAL
#define KING_HTTP3_SEND_FLAGS MSG_NOSIGNAL
#else
#define KING_HTTP3_SEND_FLAGS 0
#endif

typedef int (*king_http3_spawn_closefrom)(posix_spawn_file_actions_t *, int);

typedef struct {
    bool starting;
    int64_t restart_at;
    int64_t window_end;
    zend_long attempts;
    pid_t pid;
    int fd;
    bool busy, has_source;
    int source_fd;
    king_server_http3_lsquic_stream_state_t *target;
    int64_t deadline;
    zend_string *out;
    size_t sent;
    uint32_t length_be;
    size_t prefix_read;
    zend_string *in;
    size_t received;
} king_http3_worker;

#include "worker_descriptor.inc"

typedef struct king_http3_worker_pool {
    unsigned count;
    unsigned live;
    char *bootstrap;
    king_http3_spawn_closefrom closefrom_action;
    zend_long max_attempts;
    zend_long window_ms;
    king_http3_worker slots[KING_HTTP3_MAX_WORKERS];
} king_http3_worker_pool;

static zend_string *king_http3_pack(zval *value)
{
    smart_str data = {0};
    uint32_t length = 0;
    smart_str_appendl(&data, (const char *)&length, sizeof(length));
    php_serialize_data_t refs;
    PHP_VAR_SERIALIZE_INIT(refs);
    php_var_serialize(&data, value, &refs);
    PHP_VAR_SERIALIZE_DESTROY(refs);
    size_t payload = ZSTR_LEN(data.s) - sizeof(length);
    if (!payload || payload > KING_HTTP3_FRAME_LIMIT) {
        smart_str_free(&data);
        return NULL;
    }
    length = htonl((uint32_t)payload);
    memcpy(ZSTR_VAL(data.s), &length, sizeof(length));
    return data.s;
}

static bool king_http3_unpack(zend_string *data, zval *value)
{
    const unsigned char *cursor = (unsigned char *)ZSTR_VAL(data);
    const unsigned char *end = cursor + ZSTR_LEN(data);
    php_unserialize_data_t refs;
    HashTable classes;
    zend_hash_init(&classes, 0, NULL, NULL, 0);
    PHP_VAR_UNSERIALIZE_INIT(refs);
    php_var_unserialize_set_allowed_classes(refs, &classes);
    php_var_unserialize_set_max_depth(refs, 8);
    bool ok = php_var_unserialize(value, &cursor, end, &refs) && cursor == end && Z_TYPE_P(value) == IS_ARRAY;
    PHP_VAR_UNSERIALIZE_DESTROY(refs);
    zend_hash_destroy(&classes);
    return ok;
}

static void king_http3_deliver(king_server_http3_lsquic_stream_state_t *s, zval *response)
{
    if (s->tcp_peer) {
        king_tcp_reply(s, response);
        return;
    }
    if (king_server_http3_prepare_response_state(s->response, response, s->request->stream_id,
            s->runtime->lsquic_function_name) == SUCCESS) {
        king_server_http3_lsquic.lsquic_stream_wantwrite_fn(s->stream, 1);
    } else {
        king_server_http3_lsquic.lsquic_stream_close_fn(s->stream);
    }
}

static void king_http3_status_response(king_server_http3_lsquic_stream_state_t *s, zend_long status)
{
    zval result;
    array_init(&result);
    add_assoc_long(&result, "status", status);
    king_http3_deliver(s, &result);
    zval_ptr_dtor(&result);
}

static void king_http3_clear_job(king_http3_worker *w)
{
    if (w->has_source) close(w->source_fd);
    w->has_source = false;
    if (w->target) w->target->worker_target = NULL;
    w->target = NULL;
    if (w->out) zend_string_release(w->out);
    if (w->in) zend_string_release(w->in);
    w->out = w->in = NULL;
    w->sent = w->prefix_read = w->received = 0;
    w->busy = false;
}

static king_http3_worker *king_http3_idle_worker(king_http3_worker_pool *pool)
{
    for (unsigned i = 0; i < pool->count; i++) {
        if (pool->slots[i].fd >= 0 && !pool->slots[i].starting && !pool->slots[i].busy) return &pool->slots[i];
    }
    return NULL;
}

static void king_http3_assign_worker(king_http3_worker *w, king_server_http3_lsquic_stream_state_t *s)
{
    zval request;
    king_http3_build_handler_request(s, &request);
    w->out = king_http3_pack(&request);
    zval_ptr_dtor(&request);
    if (!w->out) {
        king_http3_status_response(s, 413);
        return;
    }
    w->target = s;
    s->worker_target = &w->target;
    w->busy = true;
    w->deadline = king_server_http3_now_ms() + KING_HTTP3_JOB_TIMEOUT_MS;
}

static void king_http3_worker_pollfds(king_http3_worker_pool *pool, struct pollfd *fds, zend_long *wait)
{
    int64_t now = king_server_http3_now_ms();
    for (unsigned i = 0; i < pool->count; i++) {
        king_http3_worker *w = &pool->slots[i];
        fds[i] = (struct pollfd){ .fd = w->fd, .events = w->out ? POLLOUT : POLLIN };
        if (w->fd < 0 && pool->max_attempts) {
            *wait = MIN(*wait, MAX(0, w->restart_at - now));
        }
        if (w->busy || w->starting) *wait = MIN(*wait, MAX(0, w->deadline - now));
    }
}

static bool king_http3_io_retry(void)
{
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
}

static bool king_http3_worker_write(king_http3_worker *w)
{
    size_t left = ZSTR_LEN(w->out) - w->sent;
    ssize_t n = send(w->fd, ZSTR_VAL(w->out) + w->sent, MIN(left, KING_HTTP3_IO_QUANTUM), KING_HTTP3_SEND_FLAGS);
    if (n <= 0) return n < 0 && king_http3_io_retry();
    w->sent += n;
    if (w->sent == ZSTR_LEN(w->out)) {
        zend_string_release(w->out);
        w->out = NULL;
    }
    return true;
}

/* Reply payload: status, field count, name/value lengths and bytes, then raw
 * body. All integers are network-order uint32. Validate both peers' bounds. */
static bool king_http3_read_u32(const char **cursor, const char *end, uint32_t *value)
{
    uint32_t wire;
    if ((size_t)(end - *cursor) < sizeof(wire)) return false;
    memcpy(&wire, *cursor, sizeof(wire));
    *cursor += sizeof(wire);
    *value = ntohl(wire);
    return true;
}

static bool king_http3_decode_reply(zend_string *frame, zval *reply, bool *upgrade, uint32_t *raw_length)
{
    const char *cursor = ZSTR_VAL(frame), *end = cursor + ZSTR_LEN(frame);
    uint32_t status, count;
    if (!king_http3_read_u32(&cursor, end, raw_length) ||
        !king_http3_read_u32(&cursor, end, &status) || (status != 101 && status < 200) || status > 599 ||
        !king_http3_read_u32(&cursor, end, &count) ||
        count > KING_SERVER_HTTP3_MAX_HEADER_BYTES / KING_HTTP3_HEADER_FIELD_OVERHEAD) return false;

    *upgrade = status == 101;
    if (*upgrade && (count || cursor != end)) return false;
    if (*upgrade) status = 200;
    array_init(reply);
    add_assoc_long(reply, "status", status);
    size_t budget = 0;
    if (count) {
        zval headers;
        array_init(&headers);
        add_assoc_zval(reply, "headers", &headers);
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t name, value;
            if (!king_http3_read_u32(&cursor, end, &name) || !king_http3_read_u32(&cursor, end, &value) ||
                !name || !king_http3_header_budget_consume(&budget, KING_SERVER_HTTP3_MAX_HEADER_BYTES, name, value) ||
                (size_t)(end - cursor) < (size_t)name + value) return false;
            zval field;
            ZVAL_STRINGL(&field, cursor + name, value);
            if (!zend_hash_str_add(Z_ARRVAL(headers), cursor, name, &field)) {
                zval *existing = zend_hash_str_find(Z_ARRVAL(headers), cursor, name);
                if (name != sizeof("set-cookie") - 1 || strncasecmp(cursor, "set-cookie", name) || !existing) {
                    zval_ptr_dtor(&field);
                    return false;
                }
                if (Z_TYPE_P(existing) == IS_STRING) {
                    zval first;
                    ZVAL_COPY_VALUE(&first, existing);
                    array_init(existing);
                    add_next_index_zval(existing, &first);
                }
                add_next_index_zval(existing, &field);
            }
            cursor += name + value;
        }
    }
    if ((size_t)(end - cursor) > KING_SERVER_HTTP3_MAX_REQUEST_BODY_BYTES) return false;
    add_assoc_stringl(reply, "body", cursor, (size_t)(end - cursor));
    return king_http3_listener_response_valid(reply);
}

static bool king_http3_worker_read(king_http3_worker *w)
{
    if (!w->busy || w->out) return false;
    if (!w->in) {
        ssize_t n = king_worker_receive_prefix(w);
        if (n <= 0) return n < 0 && king_http3_io_retry();
        w->prefix_read += n;
        if (w->prefix_read < sizeof(w->length_be)) return true;
        size_t length = ntohl(w->length_be);
        if (!length || length > KING_HTTP3_FRAME_LIMIT) return false;
        w->in = zend_string_alloc(length, 0);
        ZSTR_VAL(w->in)[length] = '\0';
    }
    size_t left = ZSTR_LEN(w->in) - w->received;
    ssize_t n = recv(w->fd, ZSTR_VAL(w->in) + w->received, MIN(left, KING_HTTP3_IO_QUANTUM), 0);
    if (n <= 0) return n < 0 && king_http3_io_retry();
    w->received += n;
    if (w->received == ZSTR_LEN(w->in)) {
        zval reply;
        ZVAL_UNDEF(&reply);
        bool upgrade = false;
        uint32_t raw_length;
        bool valid = king_http3_decode_reply(w->in, &reply, &upgrade, &raw_length);
        if (valid && w->target) {
            king_server_http3_lsquic_stream_state_t *s = w->target;
            size_t charge = ZSTR_LEN(w->in);
            if (charge > KING_HTTP3_WORKER_RESPONSES_BUDGET - s->runtime->worker_response_bytes) {
                king_http3_status_response(s, 503);
            } else {
                s->runtime->worker_response_bytes += charge;
                s->worker_response_charge = charge;
                if (upgrade) {
#ifdef KING_SERVER_HTTP_PARSER
                    if (s->tcp_peer && s->tcp_peer->ws_requested && w->has_source &&
                            king_tcp_attach_source(s, w->source_fd, raw_length)) {
                        w->has_source = false;
                        king_tcp_ws_switch(s);
                    } else
#endif
                    king_http3_status_response(s, 500);
                } else if (w->has_source && (!s->tcp_peer || !king_tcp_attach_source(s, w->source_fd, raw_length))) {
                    king_http3_status_response(s, 500);
                } else {
                    w->has_source = false;
                    king_http3_deliver(s, &reply);
                }
            }
        }
        zval_ptr_dtor(&reply);
        if (!valid) return false;
        king_http3_clear_job(w);
    }
    return true;
}

static bool king_http3_reap(king_http3_worker *w, int flags)
{
    if (!w->pid) return true;
    pid_t rc;
    do {
        rc = waitpid(w->pid, NULL, flags);
    } while (rc < 0 && errno == EINTR);
    if (rc == w->pid || (rc < 0 && errno == ECHILD)) w->pid = 0;
    return !w->pid;
}

static bool king_http3_spawn_worker(king_http3_worker *w, char *path, king_http3_spawn_closefrom closefrom_action);

/* One nonblocking readiness handshake per replacement. Never replay a job:
 * a worker may already have committed application side effects. */
static void king_http3_replace_worker(king_http3_worker_pool *pool, king_http3_worker *w, int64_t now)
{
    if (!pool->max_attempts || now < w->restart_at) return;
    if (!king_http3_reap(w, WNOHANG)) {
        w->restart_at = now + 50;
        return;
    }
    if (now >= w->window_end) {
        w->window_end = now + pool->window_ms;
        w->attempts = 0;
    }
    if (w->attempts >= pool->max_attempts) {
        w->restart_at = w->window_end;
        return;
    }
    w->attempts++;
    if (king_http3_spawn_worker(w, pool->bootstrap, pool->closefrom_action)) {
        w->starting = true;
        w->deadline = now + 5000;
    } else {
        w->restart_at = now + 100;
    }
}

static void king_http3_service_workers(king_http3_worker_pool *pool, const struct pollfd *fds, king_listener_poll *readiness)
{
    int64_t now = king_server_http3_now_ms();
    for (unsigned i = 0; i < pool->count; i++) {
        king_http3_worker *w = &pool->slots[i];
        if (w->fd < 0) {
            if (pool->max_attempts) king_http3_replace_worker(pool, w, now);
            else king_http3_reap(w, WNOHANG);
            continue;
        }
        short events = fds[i].revents;
        bool expired = (w->busy || w->starting) && now >= w->deadline;
        bool ok = !expired && !(events & (POLLERR | POLLNVAL));
        if (ok && (events & POLLOUT)) ok = king_http3_worker_write(w);
        if (ok && (events & POLLIN)) {
            if (w->starting) {
                char ack;
                ssize_t n = recv(w->fd, &ack, 1, 0);
                if (n == 1 && ack == KING_HTTP3_WORKER_READY) {
                    w->starting = false;
                    pool->live++;
                } else {
                    ok = n < 0 && king_http3_io_retry();
                }
            } else {
                ok = king_http3_worker_read(w);
            }
        }
        if (ok && !(events & POLLHUP)) continue;
        if (w->target) king_http3_status_response(w->target, expired ? 504 : 502);
        king_http3_clear_job(w);
        king_listener_forget(readiness, w->fd);
        close(w->fd);
        w->fd = -1;
        if (!w->starting) pool->live--;
        w->starting = false;
        w->restart_at = now + 100;
        if (!king_http3_reap(w, WNOHANG)) kill(w->pid, SIGKILL);
    }
}

static void king_http3_pool_destroy(king_http3_worker_pool *pool)
{
    for (unsigned i = 0; i < pool->count; i++) {
        king_http3_worker *w = &pool->slots[i];
        if (w->fd >= 0) close(w->fd);
        king_http3_clear_job(w);
    }
    /* Idle workers exit on EOF. Bound the group grace period for blocked handlers. */
    int64_t deadline = king_server_http3_now_ms() + 200;
    while (king_server_http3_now_ms() < deadline) {
        unsigned alive = 0;
        for (unsigned i = 0; i < pool->count; i++) {
            if (!king_http3_reap(&pool->slots[i], WNOHANG)) alive++;
        }
        if (!alive) break;
        usleep(1000);
    }
    for (unsigned i = 0; i < pool->count; i++) {
        king_http3_worker *w = &pool->slots[i];
        if (!king_http3_reap(w, WNOHANG)) {
            kill(w->pid, SIGKILL);
            king_http3_reap(w, 0);
        }
    }
    efree(pool->bootstrap);
    efree(pool);
}

/* Resolve the close-from file action at runtime. Never exec a worker that
 * could inherit the UDP listener, private keys' file descriptors or other IPC. */
static bool king_http3_spawn_worker(king_http3_worker *w, char *path, king_http3_spawn_closefrom closefrom_action)
{
    int pair[2];
    int type = SOCK_STREAM;
#ifdef SOCK_CLOEXEC
    type |= SOCK_CLOEXEC;
#endif
    if (socketpair(AF_UNIX, type, 0, pair) != 0) return false;
#ifndef SOCK_CLOEXEC
    if (fcntl(pair[0], F_SETFD, FD_CLOEXEC) || fcntl(pair[1], F_SETFD, FD_CLOEXEC)) {
        close(pair[0]);
        close(pair[1]);
        return false;
    }
#endif
#ifndef MSG_NOSIGNAL
#ifdef SO_NOSIGPIPE
    int on = 1;
    if (setsockopt(pair[0], SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)) ||
        setsockopt(pair[1], SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on))) {
        close(pair[0]);
        close(pair[1]);
        return false;
    }
#else
    close(pair[0]);
    close(pair[1]);
    errno = ENOTSUP;
    return false;
#endif
#endif
    posix_spawn_file_actions_t actions;
    int rc = posix_spawn_file_actions_init(&actions);
    if (!rc) {
        rc = posix_spawn_file_actions_adddup2(&actions, pair[1], KING_HTTP3_IPC_FD);
        if (!rc) rc = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        if (!rc) rc = closefrom_action(&actions, KING_HTTP3_IPC_FD + 1);
        char *argv[] = {PG(php_binary), "-r",
            "exit(king_http3_server_worker($argv[1]) ? 0 : 1);", "--", path, NULL};
        if (!rc) rc = posix_spawn(&w->pid, PG(php_binary), &actions, NULL, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(pair[1]);
    if (rc) {
        w->pid = 0;
        close(pair[0]);
        errno = rc;
        return false;
    }
    if (king_server_http3_make_socket_nonblocking(pair[0]) != SUCCESS) {
        close(pair[0]);
        kill(w->pid, SIGKILL);
        return false;
    }
    w->fd = pair[0];
    return true;
}

static bool king_http3_workers_ready(king_http3_worker_pool *pool)
{
    struct pollfd fds[KING_HTTP3_MAX_WORKERS];
    for (unsigned i = 0; i < pool->count; i++) {
        fds[i] = (struct pollfd){ .fd = pool->slots[i].fd, .events = POLLIN };
    }
    int64_t deadline = king_server_http3_now_ms() + 5000;
    while (pool->live < pool->count) {
        int64_t remaining = deadline - king_server_http3_now_ms();
        if (remaining <= 0) return false;
        int n = poll(fds, pool->count, (int)remaining);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        for (unsigned i = 0; i < pool->count; i++) {
            if (!fds[i].revents) continue;
            char ack;
            if (!(fds[i].revents & POLLIN) || recv(fds[i].fd, &ack, 1, 0) != 1 || ack != KING_HTTP3_WORKER_READY) return false;
            fds[i].fd = -1;
            pool->live++;
        }
    }
    return true;
}

/* This loop runs only in the independently exec'd PHP CLI. Blocking IPC is
 * intentional here; the listener always uses bounded nonblocking operations. */
static bool king_http3_worker_transfer(void *buf, size_t size, bool writing)
{
    char *p = buf;
    while (size) {
        ssize_t n = writing ? send(KING_HTTP3_IPC_FD, p, size, KING_HTTP3_SEND_FLAGS)
                            : recv(KING_HTTP3_IPC_FD, p, size, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        p += n;
        size -= (size_t)n;
    }
    return true;
}

static void king_http3_append_u32(smart_str *buf, uint32_t value)
{
    uint32_t wire = htonl(value);
    smart_str_appendl(buf, (char *)&wire, sizeof(wire));
}

static bool king_http3_worker_send_reply(zval *result)
{
    bool valid = king_http3_listener_response_valid(result);
    zval *body = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("body")) : NULL;
    zval *file = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("body_stream")) : NULL;
    zval *raw = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("raw_socket")) : NULL;
    zval *upgrade = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("websocket_socket")) : NULL;
    if (upgrade && (raw || file || body || zend_hash_num_elements(Z_ARRVAL_P(result)) != 1)) {
        valid = false;
        body = file = raw = upgrade = NULL;
    }
    zval *length_hint = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("raw_length")) : NULL;
    uint32_t raw_length = UINT32_MAX;
    if (length_hint) {
        if ((!raw && !file) || Z_TYPE_P(length_hint) != IS_LONG || Z_LVAL_P(length_hint) < 0 ||
                (uint64_t)Z_LVAL_P(length_hint) >= UINT32_MAX) {
            valid = false;
            body = file = raw = upgrade = NULL;
        } else raw_length = (uint32_t)Z_LVAL_P(length_hint);
    }
    if (upgrade) raw = upgrade;
    int source = -1;
    if (file || raw) {
        if (body || (file && raw) || (source = king_worker_source_fd(file ? file : raw, raw != NULL)) < 0) {
            body = NULL;
            valid = false;
        }
    }
    if (body && Z_STRLEN_P(body) > KING_SERVER_HTTP3_MAX_REQUEST_BODY_BYTES) {
        valid = false;
        body = NULL;
    }
    zval *status = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("status")) : NULL;
    zval *headers = valid ? zend_hash_str_find(Z_ARRVAL_P(result), ZEND_STRL("headers")) : NULL;
    smart_str head = {0};
    king_http3_append_u32(&head, 0);
    king_http3_append_u32(&head, raw_length);
    king_http3_append_u32(&head, valid ? (upgrade ? 101 : (status ? (uint32_t)Z_LVAL_P(status) : 200)) : 500);
    king_http3_append_u32(&head, king_response_field_count(headers));
    if (headers) {
        zend_string *name;
        zval *value;
        ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(headers), name, value) {
            for (uint32_t i = 0; i < king_field_count(value); ++i) {
                zval *field = king_field_at(value, i);
                king_http3_append_u32(&head, (uint32_t)ZSTR_LEN(name));
                king_http3_append_u32(&head, (uint32_t)Z_STRLEN_P(field));
                smart_str_append(&head, name);
                smart_str_append(&head, Z_STR_P(field));
            }
        } ZEND_HASH_FOREACH_END();
    }
    size_t body_len = body ? Z_STRLEN_P(body) : 0;
    size_t length = ZSTR_LEN(head.s) - sizeof(uint32_t) + body_len;
    if (length > KING_HTTP3_FRAME_LIMIT) {
        smart_str_free(&head);
        return false;
    }
    uint32_t wire = htonl((uint32_t)length);
    memcpy(ZSTR_VAL(head.s), &wire, sizeof(wire));
    struct iovec vec[2] = {{ZSTR_VAL(head.s), ZSTR_LEN(head.s)}, {body ? Z_STRVAL_P(body) : NULL, body_len}};
    struct msghdr msg = {0};
    msg.msg_iov = vec;
    msg.msg_iovlen = body_len ? 2 : 1;
    king_descriptor_control control = {0};
    if (source >= 0) {
        msg.msg_control = control.data;
        msg.msg_controllen = sizeof(control.data);
        struct cmsghdr *c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(source));
        memcpy(CMSG_DATA(c), &source, sizeof(source));
    }
    while (msg.msg_iovlen) {
        ssize_t sent = sendmsg(KING_HTTP3_IPC_FD, &msg, KING_HTTP3_SEND_FLAGS);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) break;
        msg.msg_control = NULL;
        msg.msg_controllen = 0;
        size_t used = (size_t)sent;
        while (msg.msg_iovlen && used >= msg.msg_iov->iov_len) {
            used -= msg.msg_iov->iov_len;
            ++msg.msg_iov;
            --msg.msg_iovlen;
        }
        if (used) {
            msg.msg_iov->iov_base = (char *)msg.msg_iov->iov_base + used;
            msg.msg_iov->iov_len -= used;
        }
    }
    smart_str_free(&head);
    return msg.msg_iovlen == 0;
}
