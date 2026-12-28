#if defined(KING_HTTP3_BACKEND_LSQUIC)
#define KING_HTTP3_QUEUE_PER_CONNECTION 16
#define KING_HTTP3_QUEUE_PER_LISTENER 64
#define KING_HTTP3_QUEUE_TIMEOUT_MS 1000

static void king_http3_status_response(king_server_http3_lsquic_stream_state_t *s, zend_long status);

struct king_http3_connection {
    unsigned waiting_count;
    TAILQ_ENTRY(king_http3_connection) ready_link;
    TAILQ_HEAD(, _king_server_http3_lsquic_stream_state) ready_streams;
    unsigned active_streams;
};

typedef struct {
    int fd;
    bool bounded, eof, deferred, websocket, regular_file;
    size_t remaining, offset, used;
    unsigned char data[16384];
} king_tcp_source;

struct _king_server_http3_lsquic_stream_state {
    king_tcp_source *source;
    struct king_tcp_peer *tcp_peer;
    unsigned tcp_slot;
    int64_t tcp_deadline;
    zend_string *body_file;
    int body_fd;
    size_t spooled_bytes;
    int64_t read_deadline;
    TAILQ_ENTRY(_king_server_http3_lsquic_stream_state) read_link;
    struct king_http3_connection *connection;
    TAILQ_ENTRY(_king_server_http3_lsquic_stream_state) ready_link;
    TAILQ_ENTRY(_king_server_http3_lsquic_stream_state) wait_link;
    int64_t queue_deadline;
    bool queued;
    size_t worker_response_charge;
    /* The worker slot is stable until engine teardown. Clear the reply target
     * as soon as the peer cancels, even if the worker is still running. */
    king_server_http3_lsquic_stream_state_t **worker_target;
    king_server_http3_runtime_t *runtime;
    lsquic_stream_t *stream;
    king_server_http3_request_state_t *request;
    king_server_http3_response_state_t *response;
    king_server_http3_request_state_t owned_request;
    king_server_http3_response_state_t owned_response;
    bool complete;
    bool headers_claimed;
    bool stream_closed;
};

/* Only connections with completed, undispatched requests are on the run queue. */
static void king_http3_queue_stream(king_server_http3_lsquic_stream_state_t *state)
{
    struct king_http3_connection *conn = state->connection;
    king_server_http3_runtime_t *runtime = state->runtime;
    if (runtime->workers && (conn->waiting_count >= KING_HTTP3_QUEUE_PER_CONNECTION ||
            runtime->waiting_count >= KING_HTTP3_QUEUE_PER_LISTENER)) {
        king_http3_status_response(state, 503);
        return;
    }
    state->queue_deadline = king_server_http3_now_ms() + KING_HTTP3_QUEUE_TIMEOUT_MS;
    TAILQ_INSERT_TAIL(&runtime->waiting_streams, state, wait_link);
    runtime->waiting_count++;
    conn->waiting_count++;
    if (TAILQ_EMPTY(&conn->ready_streams)) {
        TAILQ_INSERT_TAIL(&state->runtime->ready_connections, conn, ready_link);
    }
    TAILQ_INSERT_TAIL(&conn->ready_streams, state, ready_link);
    state->queued = true;
}

static void king_http3_unqueue_stream(king_server_http3_lsquic_stream_state_t *state)
{
    if (!state->queued) {
        return;
    }
    struct king_http3_connection *conn = state->connection;
    TAILQ_REMOVE(&state->runtime->waiting_streams, state, wait_link);
    state->runtime->waiting_count--;
    conn->waiting_count--;
    TAILQ_REMOVE(&conn->ready_streams, state, ready_link);
    if (TAILQ_EMPTY(&conn->ready_streams)) {
        TAILQ_REMOVE(&state->runtime->ready_connections, conn, ready_link);
    }
    state->queued = false;
}

static king_server_http3_lsquic_stream_state_t *king_http3_next_ready(king_server_http3_runtime_t *runtime)
{
    struct king_http3_connection *conn = TAILQ_FIRST(&runtime->ready_connections);
    if (!conn) {
        return NULL;
    }
    king_server_http3_lsquic_stream_state_t *state = TAILQ_FIRST(&conn->ready_streams);
    king_http3_unqueue_stream(state);
    if (!TAILQ_EMPTY(&conn->ready_streams)) {
        TAILQ_REMOVE(&runtime->ready_connections, conn, ready_link);
        TAILQ_INSERT_TAIL(&runtime->ready_connections, conn, ready_link);
    }
    return state;
}

static void king_http3_end_read(king_server_http3_lsquic_stream_state_t *state)
{
    if (state->read_deadline) {
        TAILQ_REMOVE(&state->runtime->reading_streams, state, read_link);
        state->read_deadline = 0;
    }
}

static void king_server_http3_free_stream_state(king_server_http3_lsquic_stream_state_t *state)
{
    king_http3_end_read(state);
    if (state->source) {
        if (state->runtime) king_listener_forget(&state->runtime->readiness, state->source->fd);
        close(state->source->fd);
        efree(state->source);
    }
    if (state->body_file) {
        if (state->body_fd >= 0) close(state->body_fd);
        unlink(ZSTR_VAL(state->body_file));
        zend_string_release(state->body_file);
        state->runtime->spooled_request_bytes -= state->spooled_bytes;
    }
    if (state->connection != NULL) {
        if (state->worker_target) *state->worker_target = NULL;
        king_http3_unqueue_stream(state);
        state->runtime->active_streams--;
        state->runtime->worker_response_bytes -= state->worker_response_charge;
        state->connection->active_streams--;
        state->runtime->buffered_request_bytes -= state->owned_request.body_bytes;
        king_server_http3_request_state_dtor(&state->owned_request);
        king_server_http3_response_state_dtor(&state->owned_response);
    }
    efree(state);
}

/* Header sets under construction belong to LSQUIC. Once claimed, their data
 * belongs to the stream. Detach first so deferred close callbacks see NULL. */
static void king_http3_expire_read(king_server_http3_lsquic_stream_state_t *state)
{
    lsquic_stream_t *stream = state->stream;
    king_server_http3_lsquic.lsquic_stream_set_ctx_fn(stream, NULL);
    king_server_http3_free_stream_state(state);
    king_server_http3_lsquic.lsquic_stream_close_fn(stream);
    if (king_server_metrics_enabled()) {
        king_server_metric("king.server.request_read_timeout", KING_METRIC_TYPE_COUNTER, 1);
    }
}

typedef struct _king_server_http3_lsquic_header_set {
    king_server_http3_request_state_t *request;
    const char *function_name;
    bool owns_request;
    char *buffer;
    size_t buffer_size;
    struct lsxpack_header header;
} king_server_http3_lsquic_header_set_t;

static socklen_t king_server_http3_lsquic_sockaddr_len(const struct sockaddr *addr)
{
    if (addr == NULL) {
        return 0;
    }

    switch (addr->sa_family) {
        case AF_INET:
            return sizeof(struct sockaddr_in);
        case AF_INET6:
            return sizeof(struct sockaddr_in6);
        default:
            return 0;
    }
}
static king_server_http3_runtime_t *king_server_http3_lsquic_runtime_from_conn(
    lsquic_conn_t *conn)
{
    if (conn == NULL || king_server_http3_lsquic.lsquic_conn_get_ctx_fn == NULL) {
        return NULL;
    }

    return (king_server_http3_runtime_t *) king_server_http3_lsquic.lsquic_conn_get_ctx_fn(conn);
}

static king_server_http3_lsquic_stream_state_t *king_server_http3_lsquic_stream_state_from_ctx(
    lsquic_stream_ctx_t *stream_ctx)
{
    return (king_server_http3_lsquic_stream_state_t *) stream_ctx;
}

static king_server_http3_lsquic_stream_state_t *king_server_http3_lsquic_stream_state_from_stream(
    lsquic_stream_t *stream)
{
    if (stream == NULL || king_server_http3_lsquic.lsquic_stream_get_ctx_fn == NULL) {
        return NULL;
    }

    return (king_server_http3_lsquic_stream_state_t *)
        king_server_http3_lsquic.lsquic_stream_get_ctx_fn(stream);
}

static void king_server_http3_lsquic_header_set_destroy(
    king_server_http3_lsquic_header_set_t *set)
{
    if (set == NULL) {
        return;
    }

    if (set->owns_request) {
        king_server_http3_request_state_dtor(set->request);
        efree(set->request);
    }
    if (set->buffer != NULL) {
        efree(set->buffer);
    }
    efree(set);
}

static void *king_server_http3_lsquic_hsi_create_header_set(
    void *hsi_ctx,
    lsquic_stream_t *stream,
    int is_push_promise)
{
    king_server_http3_runtime_t *runtime = (king_server_http3_runtime_t *) hsi_ctx;
    king_server_http3_lsquic_header_set_t *set;
    king_server_http3_lsquic_stream_state_t *stream_state =
        king_server_http3_lsquic_stream_state_from_stream(stream);

    (void) is_push_promise;

    set = ecalloc(1, sizeof(*set));
    if (runtime != NULL && runtime->persistent) {
        set->owns_request = true;
        set->request = ecalloc(1, sizeof(*set->request));
        king_server_http3_request_state_init(set->request);
        set->function_name = runtime->lsquic_function_name;
    } else if (stream_state != NULL && stream_state->runtime != NULL) {
        set->request = stream_state->request;
        set->function_name = stream_state->runtime->lsquic_function_name;
    } else if (stream == NULL && runtime != NULL) {
        /* Never attach headers from an unrecognized stream to the active
         * request. A second stream may arrive before the first finishes. */
        set->request = runtime->lsquic_request_state;
        set->function_name = runtime->lsquic_function_name;
    }

    return set;
}

static struct lsxpack_header *king_server_http3_lsquic_hsi_prepare_decode(
    void *hdr_set,
    struct lsxpack_header *hdr,
    size_t space)
{
    king_server_http3_lsquic_header_set_t *set =
        (king_server_http3_lsquic_header_set_t *) hdr_set;

    if (set == NULL) {
        return NULL;
    }

    if (set->request == NULL
        || !king_http3_header_decode_allowed(set->request->header_budget_bytes,
            KING_SERVER_HTTP3_MAX_HEADER_BYTES, space)
        || space > LSXPACK_MAX_STRLEN) {
        return NULL;
    }

    if (space == 0) {
        space = 1;
    }

    if (space > set->buffer_size) {
        set->buffer = set->buffer == NULL
            ? emalloc(space)
            : erealloc(set->buffer, space);
        set->buffer_size = space;
    }

    if (hdr != NULL) {
        hdr->buf = set->buffer;
        hdr->val_len = (lsxpack_strlen_t) space;
        return hdr;
    }

    lsxpack_header_prepare_decode(&set->header, set->buffer, 0, space);
    return &set->header;
}

static int king_server_http3_lsquic_hsi_process_header(
    void *hdr_set,
    struct lsxpack_header *hdr)
{
    king_server_http3_lsquic_header_set_t *set =
        (king_server_http3_lsquic_header_set_t *) hdr_set;
    king_server_http3_request_header_context_t context;
    const char *name;
    const char *value;

    if (hdr == NULL) {
        return 0;
    }

    if (set == NULL || set->request == NULL) {
        return -1;
    }

    name = lsxpack_header_get_name(hdr);
    value = lsxpack_header_get_value(hdr);
    if (name == NULL || value == NULL) {
        return -1;
    }

    context.state = set->request;
    context.function_name = set->function_name != NULL
        ? set->function_name
        : "king_http3_server_listen_once";
    return king_server_http3_collect_request_header(
        (uint8_t *) name,
        hdr->name_len,
        (uint8_t *) value,
        hdr->val_len,
        &context
    );
}

static void king_server_http3_lsquic_hsi_discard_header_set(void *hdr_set)
{
    king_server_http3_lsquic_header_set_destroy(
        (king_server_http3_lsquic_header_set_t *) hdr_set
    );
}

static const struct lsquic_hset_if king_server_http3_lsquic_hset_if = {
    .hsi_create_header_set = king_server_http3_lsquic_hsi_create_header_set,
    .hsi_prepare_decode = king_server_http3_lsquic_hsi_prepare_decode,
    .hsi_process_header = king_server_http3_lsquic_hsi_process_header,
    .hsi_discard_header_set = king_server_http3_lsquic_hsi_discard_header_set,
};

static int king_server_http3_lsquic_packets_out(
    void *packets_out_ctx,
    const struct lsquic_out_spec *out_spec,
    unsigned n_packets_out)
{
    king_server_http3_runtime_t *runtime = (king_server_http3_runtime_t *) packets_out_ctx;
    unsigned sent_count = 0;

    if (runtime == NULL || runtime->socket_fd < 0 || out_spec == NULL) {
        errno = EINVAL;
        return -1;
    }

    for (unsigned i = 0; i < n_packets_out; ++i) {
        struct msghdr message;
        socklen_t dest_len = king_server_http3_lsquic_sockaddr_len(out_spec[i].dest_sa);
        ssize_t sent;

        if (dest_len == 0) {
            errno = EINVAL;
            return sent_count == 0 ? -1 : (int) sent_count;
        }

        memset(&message, 0, sizeof(message));
        message.msg_name = (void *) out_spec[i].dest_sa;
        message.msg_namelen = dest_len;
        message.msg_iov = out_spec[i].iov;
        message.msg_iovlen = out_spec[i].iovlen;

        do {
            sent = sendmsg(runtime->socket_fd, &message, 0);
        } while (sent < 0 && errno == EINTR);
        if (sent < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                runtime->lsquic_write_blocked = true;
            }
            return sent_count == 0 ? -1 : (int) sent_count;
        }

        sent_count++;
    }

    return (int) sent_count;
}

static void king_server_http3_lsquic_mark_stream_cancelled_if_registered(
    king_server_http3_runtime_t *runtime)
{
    if (runtime == NULL
        || runtime->lsquic_session == NULL
        || runtime->lsquic_request_state == NULL
        || runtime->lsquic_response_state == NULL
        || !runtime->lsquic_request_state->request_stream_seen
        || !runtime->lsquic_response_state->initialized
        || runtime->lsquic_response_state->close_sent) {
        return;
    }

    king_server_local_mark_stream_cancelled_if_registered(
        runtime->lsquic_session,
        (zend_long) runtime->lsquic_request_state->stream_id,
        runtime->lsquic_function_name != NULL
            ? runtime->lsquic_function_name
            : "king_http3_server_listen_once"
    );
}

static zend_result king_server_http3_lsquic_send_response_headers(
    king_server_http3_lsquic_stream_state_t *stream_state)
{
    king_server_http3_response_state_t *response;
    struct lsxpack_header *headers;
    char **buffers;
    lsquic_http_headers_t header_list;
    int rc;

    if (stream_state == NULL
        || stream_state->runtime == NULL
        || stream_state->stream == NULL
        || stream_state->response == NULL) {
        return FAILURE;
    }

    response = stream_state->response;
    if (!response->initialized || response->headers_sent) {
        return SUCCESS;
    }

    headers = safe_emalloc(response->headers_len, sizeof(*headers), 0);
    buffers = safe_emalloc(response->headers_len, sizeof(*buffers), 0);

    for (size_t i = 0; i < response->headers_len; ++i) {
        size_t buffer_len = response->headers[i].name_len + response->headers[i].value_len;

        buffers[i] = safe_emalloc(buffer_len > 0 ? buffer_len : 1, sizeof(char), 0);
        memcpy(buffers[i], response->headers[i].name, response->headers[i].name_len);
        memcpy(
            buffers[i] + response->headers[i].name_len,
            response->headers[i].value,
            response->headers[i].value_len
        );
        lsxpack_header_set_offset2(
            &headers[i],
            buffers[i],
            0,
            response->headers[i].name_len,
            response->headers[i].name_len,
            response->headers[i].value_len
        );
    }

    header_list.count = (int) response->headers_len;
    header_list.headers = headers;
    rc = king_server_http3_lsquic.lsquic_stream_send_headers_fn(
        stream_state->stream,
        &header_list,
        response->body == NULL || ZSTR_LEN(response->body) == 0
    );

    for (size_t i = 0; i < response->headers_len; ++i) {
        efree(buffers[i]);
    }
    efree(buffers);
    efree(headers);

    if (rc != 0) {

        return FAILURE;
    }

    response->headers_sent = true;
    return SUCCESS;
}

static zend_result king_server_http3_lsquic_write_response_body(
    king_server_http3_lsquic_stream_state_t *stream_state)
{
    king_server_http3_response_state_t *response;

    if (stream_state == NULL
        || stream_state->runtime == NULL
        || stream_state->stream == NULL
        || stream_state->response == NULL) {
        return FAILURE;
    }

    response = stream_state->response;
    if (!response->initialized || response->close_sent) {
        return SUCCESS;
    }

    if (response->body == NULL || ZSTR_LEN(response->body) == 0) {
        (void) king_server_http3_lsquic.lsquic_stream_shutdown_fn(stream_state->stream, 1);
        if (!stream_state->runtime->persistent) {
            king_server_http3_lsquic.lsquic_stream_wantread_fn(stream_state->stream, 1);
        }
        response->goaway_sent = true;
        response->close_sent = true;
        response->close_grace_deadline_ms = king_server_http3_now_ms() + KING_SERVER_HTTP3_CLOSE_GRACE_MS;

        return SUCCESS;
    }

    while (response->body != NULL && response->body_offset < ZSTR_LEN(response->body)) {
        ssize_t written = king_server_http3_lsquic.lsquic_stream_write_fn(
            stream_state->stream,
            ZSTR_VAL(response->body) + response->body_offset,
            ZSTR_LEN(response->body) - response->body_offset
        );

        if (written < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return SUCCESS;
            }

            return FAILURE;
        }

        if (written == 0) {
            return SUCCESS;
        }

        response->body_offset += (size_t) written;
    }

    if (king_server_http3_lsquic.lsquic_stream_shutdown_fn(stream_state->stream, 1) != 0) {

        return FAILURE;
    }

    if (!stream_state->runtime->persistent) {
        king_server_http3_lsquic.lsquic_stream_wantread_fn(stream_state->stream, 1);
    }
    response->goaway_sent = true;
    response->close_sent = true;
    response->close_grace_deadline_ms = king_server_http3_now_ms() + KING_SERVER_HTTP3_CLOSE_GRACE_MS;

    return SUCCESS;
}

static zend_result king_server_http3_lsquic_claim_request_headers(
    king_server_http3_lsquic_stream_state_t *stream_state)
{
    king_server_http3_lsquic_header_set_t *set;

    if (stream_state == NULL || stream_state->stream == NULL || stream_state->headers_claimed) {
        return SUCCESS;
    }

    set = (king_server_http3_lsquic_header_set_t *)
        king_server_http3_lsquic.lsquic_stream_get_hset_fn(stream_state->stream);
    if (stream_state->runtime->persistent) {
        if (set == NULL || !set->owns_request) {
            king_server_http3_lsquic_header_set_destroy(set);
            return FAILURE;
        }
        stream_state->owned_request = *set->request;
        stream_state->owned_request.stream_id = king_server_http3_lsquic.lsquic_stream_id_fn(stream_state->stream);
        efree(set->request);
        set->owns_request = false;
    }
    king_server_http3_lsquic_header_set_destroy(set);
    stream_state->headers_claimed = true;
    return SUCCESS;
}

static zend_result king_server_http3_lsquic_read_request(
    king_server_http3_lsquic_stream_state_t *stream_state)
{
    uint8_t buffer[4096];
    king_server_http3_request_state_t *request;

    if (stream_state == NULL
        || stream_state->runtime == NULL
        || stream_state->stream == NULL
        || stream_state->request == NULL) {
        return FAILURE;
    }

    request = stream_state->request;
    if (king_server_http3_lsquic_claim_request_headers(stream_state) != SUCCESS) {

        return FAILURE;
    }

    for (;;) {
        ssize_t read = king_server_http3_lsquic.lsquic_stream_read_fn(
            stream_state->stream,
            buffer,
            sizeof(buffer)
        );

        if (read < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return SUCCESS;
            }

            return FAILURE;
        }

        if (read == 0) {
            if (stream_state->connection && !stream_state->complete) {
                /* FIN ends the input; LSQUIC returns stream credit only after
                 * the application explicitly shuts down both directions. */
                if (king_server_http3_lsquic.lsquic_stream_shutdown_fn(stream_state->stream, SHUT_RD) != 0) {
                    return FAILURE;
                }
                king_http3_end_read(stream_state);
                king_http3_queue_stream(stream_state);
            }
            stream_state->complete = true;
            if (stream_state->runtime->lsquic_request_complete != NULL) {
                *stream_state->runtime->lsquic_request_complete = true;
            }
            king_server_http3_lsquic.lsquic_stream_wantread_fn(stream_state->stream, 0);
            return SUCCESS;
        }

        if ((size_t) read > KING_SERVER_HTTP3_MAX_REQUEST_BODY_BYTES - request->body_bytes) {

            king_server_local_set_errorf(
                "%s() received an HTTP/3 request body that exceeds the request body limit.",
                stream_state->runtime->lsquic_function_name
            );
            return FAILURE;
        }

        if (stream_state->connection) {
            if ((size_t) read > KING_HTTP3_REQUEST_BODY_BUDGET - stream_state->runtime->buffered_request_bytes) {
                return FAILURE;
            }
            stream_state->runtime->buffered_request_bytes += (size_t) read;
        }
        request->body_bytes += (size_t) read;
        smart_str_appendl(&request->body, (const char *) buffer, (size_t) read);
    }
}

static lsquic_conn_ctx_t *king_server_http3_lsquic_on_new_conn(
    void *stream_if_ctx,
    lsquic_conn_t *conn)
{
    king_server_http3_runtime_t *runtime = (king_server_http3_runtime_t *) stream_if_ctx;

    if (runtime != NULL && !runtime->persistent) {
        runtime->lsquic_conn = conn;
        if (king_server_http3_lsquic.lsquic_conn_set_ctx_fn != NULL) {
            king_server_http3_lsquic.lsquic_conn_set_ctx_fn(conn, runtime);
        }
    }

    return (lsquic_conn_ctx_t *) runtime;
}

static void king_server_http3_lsquic_on_conn_closed(lsquic_conn_t *conn)
{
    king_server_http3_runtime_t *runtime = king_server_http3_lsquic_runtime_from_conn(conn);

    if (runtime != NULL) {
        runtime->lsquic_connection_closed = true;
        king_server_http3_lsquic.lsquic_conn_set_ctx_fn(conn, NULL);
    }
}

static lsquic_stream_ctx_t *king_server_http3_lsquic_on_new_stream(
    void *stream_if_ctx,
    lsquic_stream_t *stream)
{
    king_server_http3_runtime_t *runtime = (king_server_http3_runtime_t *) stream_if_ctx;
    king_server_http3_lsquic_stream_state_t *stream_state;

    if (!runtime || !stream) {
        return NULL;
    }
    struct king_http3_connection *connection = NULL;
    if (runtime->persistent) {
        lsquic_conn_t *conn = king_server_http3_lsquic.lsquic_stream_conn_fn(stream);
        connection = king_server_http3_lsquic.lsquic_conn_get_ctx_fn(conn);
        if (!connection || connection->active_streams >= KING_HTTP3_MAX_STREAMS_PER_CONNECTION ||
            runtime->active_streams >= KING_HTTP3_MAX_ACTIVE_STREAMS) {
            king_server_http3_lsquic.lsquic_stream_close_fn(stream);
            return NULL;
        }
    } else if (runtime->lsquic_stream_state != NULL) {
        runtime->lsquic_request_failed = true;
        return NULL;
    }

    stream_state = ecalloc(1, sizeof(*stream_state));
    stream_state->runtime = runtime;
    stream_state->stream = stream;
    if (connection) {
        stream_state->connection = connection;
        connection->active_streams++;
        runtime->active_streams++;
        stream_state->read_deadline = king_server_http3_now_ms() + KING_SERVER_REQUEST_READ_TIMEOUT_MS;
        TAILQ_INSERT_TAIL(&runtime->reading_streams, stream_state, read_link);
        stream_state->request = &stream_state->owned_request;
        stream_state->response = &stream_state->owned_response;
    } else {
        stream_state->request = runtime->lsquic_request_state;
        stream_state->response = runtime->lsquic_response_state;
        runtime->lsquic_stream_state = stream_state;
    }

    if (runtime->lsquic_request_state != NULL) {
        runtime->lsquic_request_state->request_stream_seen = true;
        runtime->lsquic_request_state->stream_id =
            king_server_http3_lsquic.lsquic_stream_id_fn(stream);
    }

    if (king_server_http3_lsquic.lsquic_stream_set_ctx_fn != NULL) {
        king_server_http3_lsquic.lsquic_stream_set_ctx_fn(stream, stream_state);
    }
    king_server_http3_lsquic.lsquic_stream_wantread_fn(stream, 1);
    return (lsquic_stream_ctx_t *) stream_state;
}

static void king_server_http3_lsquic_on_read(
    lsquic_stream_t *stream,
    lsquic_stream_ctx_t *stream_ctx)
{
    king_server_http3_lsquic_stream_state_t *stream_state =
        king_server_http3_lsquic_stream_state_from_ctx(stream_ctx);

    if (stream_state && stream_state->read_deadline &&
        king_server_http3_now_ms() >= stream_state->read_deadline) {
        king_http3_expire_read(stream_state);
        return;
    }
    if (king_server_http3_lsquic_read_request(stream_state) != SUCCESS
        && stream_state != NULL
        && stream_state->runtime != NULL) {
        if (stream_state->runtime->persistent) {
            king_server_http3_lsquic.lsquic_stream_close_fn(stream);
        } else {
            stream_state->runtime->lsquic_request_failed = true;
        }
    }
}

static void king_server_http3_lsquic_on_write(
    lsquic_stream_t *stream,
    lsquic_stream_ctx_t *stream_ctx)
{
    king_server_http3_lsquic_stream_state_t *stream_state =
        king_server_http3_lsquic_stream_state_from_ctx(stream_ctx);

    if (stream_state == NULL || stream_state->runtime == NULL) {
        return;
    }

    zend_result rc;
    if (stream_state->response != NULL && !stream_state->response->headers_sent) {
        rc = king_server_http3_lsquic_send_response_headers(stream_state);
    } else {
        rc = king_server_http3_lsquic_write_response_body(stream_state);
    }
    if (rc != SUCCESS) {
        if (stream_state->runtime->persistent) {
            king_server_http3_lsquic.lsquic_stream_close_fn(stream);
        } else {
            stream_state->runtime->lsquic_response_failed = true;
        }
    }
}

static void king_server_http3_lsquic_on_close(
    lsquic_stream_t *stream,
    lsquic_stream_ctx_t *stream_ctx)
{
    king_server_http3_lsquic_stream_state_t *stream_state =
        king_server_http3_lsquic_stream_state_from_ctx(stream_ctx);

    if (stream_state != NULL) {
        stream_state->stream_closed = true;
        if (stream_state->runtime != NULL) {
            king_server_http3_lsquic_mark_stream_cancelled_if_registered(stream_state->runtime);
        }
        if (stream_state->runtime != NULL && stream_state->runtime->lsquic_stream_state == stream_state) {
            stream_state->runtime->lsquic_stream_state = NULL;
        }
        if (stream_state->stream == stream) {
            stream_state->stream = NULL;
        }
        king_server_http3_free_stream_state(stream_state);
    }
}

static lsquic_conn_ctx_t *king_http3_persistent_new_conn(void *ctx, lsquic_conn_t *conn)
{
    struct king_http3_connection *state = ecalloc(1, sizeof(*state));
    TAILQ_INIT(&state->ready_streams);
    return (lsquic_conn_ctx_t *)state;
}

static void king_http3_persistent_conn_closed(lsquic_conn_t *conn)
{
    /* LSQUIC delivers stream close callbacks before destroying their connection. */
    struct king_http3_connection *state = king_server_http3_lsquic.lsquic_conn_get_ctx_fn(conn);
    king_server_http3_lsquic.lsquic_conn_set_ctx_fn(conn, NULL);
    if (state) efree(state);
}

static void king_http3_persistent_reset(lsquic_stream_t *stream, lsquic_stream_ctx_t *ctx, int how)
{
    king_server_http3_lsquic_stream_state_t *state = king_server_http3_lsquic_stream_state_from_ctx(ctx);
    if (!state) return;
    king_http3_end_read(state);
    if (state->worker_target) {
        *state->worker_target = NULL;
        state->worker_target = NULL;
    }
    king_http3_unqueue_stream(state);
    state->complete = true;
    king_server_http3_lsquic.lsquic_stream_close_fn(stream);
}

static const struct lsquic_stream_if king_http3_persistent_stream_if = {
    .on_new_conn = king_http3_persistent_new_conn,
    .on_conn_closed = king_http3_persistent_conn_closed,
    .on_new_stream = king_server_http3_lsquic_on_new_stream,
    .on_read = king_server_http3_lsquic_on_read,
    .on_write = king_server_http3_lsquic_on_write,
    .on_close = king_server_http3_lsquic_on_close,
    .on_reset = king_http3_persistent_reset,
};

static const struct lsquic_stream_if king_server_http3_lsquic_stream_if = {
    .on_new_conn = king_server_http3_lsquic_on_new_conn,
    .on_conn_closed = king_server_http3_lsquic_on_conn_closed,
    .on_new_stream = king_server_http3_lsquic_on_new_stream,
    .on_read = king_server_http3_lsquic_on_read,
    .on_write = king_server_http3_lsquic_on_write,
    .on_close = king_server_http3_lsquic_on_close,
};

#endif
