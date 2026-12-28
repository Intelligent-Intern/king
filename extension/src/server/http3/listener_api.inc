/* A resource owns one bound socket, TLS context and LSQUIC engine. */
static int king_http3_listener_type;
#if defined(KING_HTTP3_BACKEND_LSQUIC)
/* A repeated Set-Cookie is a list of independent fields. Never coalesce
 * cookies with commas, including in the worker protocol. */
static uint32_t king_field_count(zval *value)
{
    return Z_TYPE_P(value) == IS_ARRAY ? zend_hash_num_elements(Z_ARRVAL_P(value)) : 1;
}

static zval *king_field_at(zval *value, uint32_t i)
{
    return Z_TYPE_P(value) == IS_ARRAY ? zend_hash_index_find(Z_ARRVAL_P(value), i) : value;
}

static uint32_t king_response_field_count(zval *headers)
{
    uint32_t count = 0;
    zval *value;
    if (headers) {
        ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(headers), value) {
            count += king_field_count(value);
        } ZEND_HASH_FOREACH_END();
    }
    return count;
}

#include "tcp_listener.inc"
static void king_http3_pool_destroy(struct king_http3_worker_pool *pool);
#endif

static void king_http3_listener_destroy(zend_resource *resource)
{
    king_server_http3_runtime_t *runtime = resource->ptr;
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    king_listener_reset(&runtime->readiness);
    king_tcp_destroy(runtime->tcp);
#endif
    king_server_http3_runtime_destroy(runtime);
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    if (runtime->workers) king_http3_pool_destroy(runtime->workers);
#endif
    efree(runtime);
}

int king_http3_listener_register(int module_number)
{
    king_http3_listener_type = zend_register_list_destructors_ex(
        king_http3_listener_destroy, NULL, "King HTTP/3 listener", module_number);
    return king_http3_listener_type < 0 ? FAILURE : SUCCESS;
}

PHP_FUNCTION(king_http3_server_open)
{
    zend_string *host;
    zend_long port;
    zval *config;
    zend_string *server_name = NULL;
    HashTable *tcp_hosts = NULL;
    zend_string *body_dir = NULL;
    bool tcp_only = false;
    ZEND_PARSE_PARAMETERS_START(3, 7)
        Z_PARAM_PATH_STR(host)
        Z_PARAM_LONG(port)
        Z_PARAM_ZVAL(config)
        Z_PARAM_OPTIONAL
        Z_PARAM_PATH_STR_OR_NULL(server_name)
        Z_PARAM_ARRAY_HT(tcp_hosts)
        Z_PARAM_PATH_STR_OR_NULL(body_dir)
        Z_PARAM_BOOL(tcp_only)
    ZEND_PARSE_PARAMETERS_END();
    if (!ZSTR_LEN(host) || port < 1 || port > 65535) {
        zend_value_error("A bind host and port between 1 and 65535 are required");
        RETURN_THROWS();
    }
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    const char *name = "king_http3_server_open";
    king_server_http3_options_t options = {0};
    if (king_system_require_admission(name, "http_listener_accepts") != SUCCESS) RETURN_FALSE;
    if (king_server_http3_ensure_lsquic_ready() != SUCCESS) {
        king_server_local_set_errorf("%s() %s", name, king_server_http3_lsquic.load_error);
        RETURN_FALSE;
    }
    king_server_http3_runtime_t *runtime = ecalloc(1, sizeof(*runtime));
    runtime->socket_fd = -1;
    runtime->persistent = true;
    runtime->lsquic_function_name = "king_http3_server_poll";
    bool ready = king_server_http3_parse_options(config, &options, name) == SUCCESS
        && king_server_http3_open_listener_socket(ZSTR_VAL(host), port, runtime, name, tcp_only) == SUCCESS
        && king_server_http3_lsquic_runtime_init(runtime, &options, name) == SUCCESS;
    if (tcp_only) options.advertise_h3 = false;
    if (ready && (tcp_only || body_dir || (tcp_hosts && zend_hash_num_elements(tcp_hosts))) &&
        (!server_name || !(options.enable_h1 || options.enable_h2))) {
        king_set_error("TCP options require a server name and at least one TCP protocol.");
        ready = false;
    }
    if (ready && server_name && (options.enable_h1 || options.enable_h2)) {
        ready = king_tcp_open(runtime, &options, server_name, port, tcp_hosts, body_dir);
    }
    king_server_http3_options_destroy(&options);
    if (!ready) {
        king_server_http3_runtime_destroy(runtime);
        efree(runtime);
        if (EG(exception)) RETURN_THROWS();
        RETURN_FALSE;
    }
    RETURN_RES(zend_register_resource(runtime, king_http3_listener_type));
#else
    king_set_error("king_http3_server_open() requires the LSQUIC backend.");
    RETURN_FALSE;
#endif
}

#if defined(KING_HTTP3_BACKEND_LSQUIC)
static bool king_http3_listener_response_valid(zval *result)
{
    if (Z_TYPE_P(result) != IS_ARRAY) return false;
    HashTable *fields = Z_ARRVAL_P(result);
    zval *body = zend_hash_str_find(fields, ZEND_STRL("body"));
    zval *status = zend_hash_str_find(fields, ZEND_STRL("status"));
    zval *headers = zend_hash_str_find(fields, ZEND_STRL("headers"));
    if ((body && Z_TYPE_P(body) != IS_STRING)
        || (status && (Z_TYPE_P(status) != IS_LONG || Z_LVAL_P(status) < 200 || Z_LVAL_P(status) > 599))) return false;
    if (!headers) return true;
    if (Z_TYPE_P(headers) != IS_ARRAY) return false;
    zend_string *key;
    zval *value;
    size_t bytes = 0;
    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(headers), key, value) {
        if (!key || !ZSTR_LEN(key) ||
            strspn(ZSTR_VAL(key), "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'*+-.^_`|~") != ZSTR_LEN(key))
            return false;
        if (Z_TYPE_P(value) == IS_ARRAY &&
            (!zend_string_equals_literal_ci(key, "set-cookie") || !zend_array_is_list(Z_ARRVAL_P(value)) ||
             !zend_hash_num_elements(Z_ARRVAL_P(value)))) return false;
        for (uint32_t i = 0; i < king_field_count(value); ++i) {
            zval *field = king_field_at(value, i);
            if (!field || Z_TYPE_P(field) != IS_STRING ||
                memchr(Z_STRVAL_P(field), 0, Z_STRLEN_P(field)) || strpbrk(Z_STRVAL_P(field), "\r\n") ||
                !king_http3_header_budget_consume(&bytes, KING_SERVER_HTTP3_MAX_HEADER_BYTES,
                    ZSTR_LEN(key), Z_STRLEN_P(field))) return false;
        }
    } ZEND_HASH_FOREACH_END();
    return true;
}

static void king_http3_build_handler_request(king_server_http3_lsquic_stream_state_t *s, zval *request)
{
    king_server_http3_request_state_t *req = s->request;
    array_init(request);
    add_assoc_str(request, "method", zend_string_copy(req->method));
    add_assoc_str(request, "uri", zend_string_copy(req->path));
    add_assoc_string(request, "protocol", s->tcp_peer ? king_tcp_protocol(s->tcp_peer) : "http/3");
    add_assoc_string(request, "scheme", "https");
    if (s->tcp_peer) add_assoc_string(request, "remote_addr", s->tcp_peer->address);
#ifdef KING_SERVER_HTTP_PARSER
    if (s->tcp_peer && s->tcp_peer->ws_requested) add_assoc_bool(request, "websocket", true);
#endif
    if (req->authority) add_assoc_str(request, "authority", zend_string_copy(req->authority));
    king_server_local_add_normalized_target_fields(request);
    king_join_request_cookies(&req->headers);
    Z_TRY_ADDREF(req->headers);
    add_assoc_zval(request, "headers", &req->headers);
    if (s->body_file) {
        add_assoc_str(request, "body_file", zend_string_copy(s->body_file));
        add_assoc_long(request, "body_length", (zend_long)s->spooled_bytes);
    }
    if (req->body.s) {
        smart_str_0(&req->body);
        add_assoc_str(request, "body", zend_string_copy(req->body.s));
    } else {
        add_assoc_string(request, "body", "");
    }
}

static zend_result king_http3_listener_dispatch(king_server_http3_lsquic_stream_state_t *s,
    zend_fcall_info *call, zend_fcall_info_cache *cache)
{
    zval request, result;
    king_http3_build_handler_request(s, &request);
    ZVAL_UNDEF(&result);
    call->params = &request;
    call->param_count = 1;
    call->retval = &result;
    zend_result rc = zend_call_function(call, cache);
    zval_ptr_dtor(&request);
    if (rc == SUCCESS && !EG(exception) && !king_http3_listener_response_valid(&result)) {
        zend_value_error("The HTTP/3 handler must return a valid status, header map and string body");
    }
    if (s->tcp_peer) {
        if (rc == SUCCESS && !EG(exception)) king_tcp_reply(s, &result);
        zval_ptr_dtor(&result);
        return EG(exception) ? FAILURE : rc;
    }
    if (rc == SUCCESS && !EG(exception)) {
        rc = king_server_http3_prepare_response_state(s->response, &result, s->request->stream_id,
            s->runtime->lsquic_function_name);
    } else {
        rc = FAILURE;
    }
    zval_ptr_dtor(&result);
    if (rc == SUCCESS) king_server_http3_lsquic.lsquic_stream_wantwrite_fn(s->stream, 1);
    else king_server_http3_lsquic.lsquic_stream_close_fn(s->stream);
    return rc;
}

#include "worker_pool.inc"

static zend_result king_http3_listener_tick(king_server_http3_runtime_t *runtime,
    zend_fcall_info *call, zend_fcall_info_cache *cache, int timeout)
{
    const char *name = runtime->lsquic_function_name;
    if (king_server_http3_lsquic_runtime_process_egress(runtime, name) != SUCCESS) return FAILURE;
    king_http3_worker_pool *pool = runtime->workers;
    bool can_dispatch = !pool || king_http3_idle_worker(pool) || !pool->live;
    if (can_dispatch && !TAILQ_EMPTY(&runtime->ready_connections)) timeout = 0;
    zend_long tick = MIN(king_server_http3_lsquic_poll_timeout_ms(runtime, timeout), timeout);
    king_server_http3_lsquic_stream_state_t *oldest = TAILQ_FIRST(&runtime->waiting_streams);
    /* Both queues are ordered by absolute deadline. Sample the clock once
     * so rounding at the boundary can never produce a negative poll timeout. */
    king_server_http3_lsquic_stream_state_t *reading = TAILQ_FIRST(&runtime->reading_streams);
    if ((pool && oldest) || reading) {
        int64_t now = king_server_http3_now_ms();
        if (pool && oldest) tick = MIN(tick, MAX(0, oldest->queue_deadline - now));
        if (reading) tick = MIN(tick, MAX(0, reading->read_deadline - now));
    }
    struct pollfd fds[1 + KING_HTTP3_MAX_WORKERS + 1 + KING_TCP_PEERS + KING_HTTP3_MAX_ACTIVE_STREAMS];
    fds[0] = (struct pollfd){ .fd = runtime->socket_fd,
        .events = POLLIN | (runtime->lsquic_write_blocked ? POLLOUT : 0) };
    if (pool) king_http3_worker_pollfds(pool, fds + 1, &tick);
    unsigned base = 1 + (pool ? pool->count : 0);
    unsigned nfds = runtime->tcp ? king_tcp_pollfds(runtime->tcp, fds + base, &tick) : 0;
    if (king_server_metrics_enabled()) {
        int64_t now = king_server_http3_now_ms();
        if (!runtime->next_metric_tick_ms || now >= runtime->next_metric_tick_ms) {
            if (runtime->next_metric_tick_ms) {
                king_server_metric("king.server.loop_lag_ms", KING_METRIC_TYPE_HISTOGRAM, now - runtime->next_metric_tick_ms);
            }
            runtime->next_metric_tick_ms = now + 250;
        }
        tick = MIN(tick, runtime->next_metric_tick_ms - now);
    }
    int rc = king_listener_wait(&runtime->readiness, fds, base + nfds, (int)tick);
    if (rc < 0 && errno == EINTR) return SUCCESS;
    king_listener_metrics(&runtime->readiness);
    if (rc < 0 || (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) {
        king_server_local_set_errorf("%s() UDP socket poll failed", name);
        return FAILURE;
    }
    if (!TAILQ_EMPTY(&runtime->reading_streams)) {
        int64_t now = king_server_http3_now_ms();
        while ((reading = TAILQ_FIRST(&runtime->reading_streams)) && reading->read_deadline <= now) {
            king_http3_expire_read(reading);
        }
    }
    if (runtime->tcp && !king_tcp_service(runtime->tcp, fds + base)) return FAILURE;
    if (fds[0].revents & POLLOUT) runtime->lsquic_write_blocked = false;
    if (fds[0].revents & POLLIN) {
        unsigned char packet[65536];
        for (unsigned i = 0; i < 32; ++i) {
            struct sockaddr_storage from;
            socklen_t len = sizeof(from);
            ssize_t n = recvfrom(fds[0].fd, packet, sizeof(packet), 0, (struct sockaddr *)&from, &len);
            if (n < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
                king_server_local_set_errorf("%s() UDP receive failed (errno %d)", name, errno);
                return FAILURE;
            }
            if (n > 0) (void) king_server_http3_lsquic_runtime_packet_in(runtime,
                packet, (size_t)n, (struct sockaddr *)&from, 0);
        }
    }
    if (king_server_http3_lsquic_runtime_process_egress(runtime, name) != SUCCESS) return FAILURE;
    king_http3_worker *idle = NULL;
    if (pool) {
        int64_t now = king_server_http3_now_ms();
        while ((oldest = TAILQ_FIRST(&runtime->waiting_streams)) && oldest->queue_deadline <= now) {
            if (king_server_metrics_enabled()) king_server_metric("king.server.queue_expired", KING_METRIC_TYPE_COUNTER, 1);
            king_http3_unqueue_stream(oldest);
            king_http3_status_response(oldest, 503);
        }
        king_http3_service_workers(pool, fds + 1, &runtime->readiness);
        idle = king_http3_idle_worker(pool);
        if (!idle && pool->live) return SUCCESS;
    }
    king_server_http3_lsquic_stream_state_t *s = king_http3_next_ready(runtime);
    if (!s) return SUCCESS;
    if (king_server_metrics_enabled()) {
        int64_t queued_at = s->queue_deadline - KING_HTTP3_QUEUE_TIMEOUT_MS;
        king_server_metric("king.server.queue_wait_ms", KING_METRIC_TYPE_HISTOGRAM, king_server_http3_now_ms() - queued_at);
    }
    if (!s->request->method || !s->request->path) {
        king_server_http3_lsquic.lsquic_stream_close_fn(s->stream);
    } else if (idle) {
        king_http3_assign_worker(idle, s);
    } else if (pool) {
        king_http3_status_response(s, 503);
    } else if (king_http3_listener_dispatch(s, call, cache) != SUCCESS) {
        return FAILURE;
    }
    return king_server_http3_lsquic_runtime_process_egress(runtime, name);
}
#endif

PHP_FUNCTION(king_http3_server_reload_tcp_tls)
{
    zval *handle, *config;
    HashTable *hosts = NULL;
    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_RESOURCE(handle)
        Z_PARAM_ZVAL(config)
        Z_PARAM_OPTIONAL
        Z_PARAM_ARRAY_HT(hosts)
    ZEND_PARSE_PARAMETERS_END();
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    king_server_http3_runtime_t *runtime = zend_fetch_resource(Z_RES_P(handle),
        "King HTTP/3 listener", king_http3_listener_type);
    if (!runtime || runtime->polling || !runtime->tcp) {
        king_set_error("TCP certificate reload requires an idle TCP listener.");
        RETURN_FALSE;
    }
    king_tcp_server *server = runtime->tcp;
    king_tcp_server next = {.name = server->name};
    king_server_http3_options_t options = {0};
    const char *name = "king_http3_server_reload_tcp_tls";
    if (king_server_http3_parse_options(config, &options, name) == SUCCESS)
        next.ctx = king_server_http3_lsquic_create_ssl_ctx(&options, name);
    bool ok = next.ctx && king_tcp_configure_hosts(&next, &options, hosts);
    king_server_http3_options_destroy(&options);
    if (ok && !king_tcp_cert_matches(next.ctx, server->name)) {
        king_set_error("Primary TCP certificate does not match the listener.");
        ok = false;
    }
    if (!ok) {
        king_tcp_release_hosts(&next);
        if (EG(exception)) RETURN_THROWS();
        RETURN_FALSE;
    }
    /* SSL instances hold their own context references. Callbacks always
     * point to the long-lived listener, never to the temporary table. */
    SSL_CTX_set_alpn_select_cb(next.ctx, king_tcp_alpn, server);
    if (next.host_count) SSL_CTX_set_tlsext_servername_arg(next.ctx, server);
    for (unsigned i = 0; i < next.host_count; ++i)
        SSL_CTX_set_alpn_select_cb(next.hosts[i].ctx, king_tcp_alpn, server);
    king_tcp_release_hosts(server);
    server->ctx = next.ctx;
    server->hosts = next.hosts;
    server->host_count = next.host_count;
    RETURN_TRUE;
#else
    king_set_error("TCP certificate reload requires the LSQUIC backend.");
    RETURN_FALSE;
#endif
}

PHP_FUNCTION(king_http3_server_poll)
{
    zval *handle;
    zend_fcall_info call = {0};
    zend_fcall_info_cache cache;
    zend_long timeout = 1000;
    ZEND_PARSE_PARAMETERS_START(1, 3)
        Z_PARAM_RESOURCE(handle)
        Z_PARAM_OPTIONAL
        Z_PARAM_FUNC_OR_NULL(call, cache)
        Z_PARAM_LONG(timeout)
    ZEND_PARSE_PARAMETERS_END();
    if (timeout < 0 || timeout > INT_MAX) {
        zend_argument_value_error(3, "is outside the supported millisecond range");
        RETURN_THROWS();
    }
    king_server_http3_runtime_t *runtime = zend_fetch_resource(Z_RES_P(handle),
        "King HTTP/3 listener", king_http3_listener_type);
    if (!runtime) RETURN_FALSE;
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    if ((runtime->workers && call.size) || (!runtime->workers && !call.size)) {
        zend_argument_value_error(2, "must be null in worker mode and callable in inline mode");
        RETURN_THROWS();
    }
    if (runtime->polling) {
        zend_throw_error(NULL, "HTTP/3 listener is already polling");
        RETURN_THROWS();
    }
    runtime->polling = true;
    zend_result rc = king_http3_listener_tick(runtime, &call, &cache, (int) timeout);
    runtime->polling = false;
    if (EG(exception)) RETURN_THROWS();
    RETURN_BOOL(rc == SUCCESS);
#else
    RETURN_FALSE;
#endif
}

PHP_FUNCTION(king_http3_server_close)
{
    zval *handle;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_RESOURCE(handle)
    ZEND_PARSE_PARAMETERS_END();
    king_server_http3_runtime_t *runtime = zend_fetch_resource(Z_RES_P(handle),
        "King HTTP/3 listener", king_http3_listener_type);
    if (!runtime) RETURN_THROWS();
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    if (runtime->polling) {
        zend_throw_error(NULL, "Close the HTTP/3 listener after poll returns");
        RETURN_THROWS();
    }
#endif
    zend_list_close(Z_RES_P(handle));
}

PHP_FUNCTION(king_http3_server_start_workers)
{
    zval *handle;
    zend_string *bootstrap;
    zend_long count = 0;
    bool default_count = true;
    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_RESOURCE(handle)
        Z_PARAM_PATH_STR(bootstrap)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG_OR_NULL(count, default_count)
    ZEND_PARSE_PARAMETERS_END();
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    king_server_http3_runtime_t *runtime = zend_fetch_resource(Z_RES_P(handle),
        "King HTTP/3 listener", king_http3_listener_type);
    if (!runtime) RETURN_FALSE;
    if (runtime->polling || runtime->workers) {
        zend_throw_error(NULL, "Start the HTTP/3 worker pool once, outside poll");
        RETURN_THROWS();
    }
    zend_function *proc_open = zend_hash_str_find_ptr(EG(function_table), ZEND_STRL("proc_open"));
    if (strcmp(sapi_module.name, "cli") != 0 || !PG(php_binary) ||
        !proc_open || proc_open->type != ZEND_INTERNAL_FUNCTION) {
        king_set_error("Starting HTTP/3 workers requires a CLI supervisor permitted to launch independent PHP processes.");
        RETURN_FALSE;
    }
    if (default_count) count = king_cluster_config.cluster_workers ? king_cluster_config.cluster_workers : 2;
    if (count < 1 || count > KING_HTTP3_MAX_WORKERS) {
        zend_argument_value_error(3, "must be between 1 and %d", KING_HTTP3_MAX_WORKERS);
        RETURN_THROWS();
    }
    king_http3_spawn_closefrom closefrom_action = (king_http3_spawn_closefrom)
        dlsym(RTLD_DEFAULT, "posix_spawn_file_actions_addclosefrom_np");
    if (!closefrom_action) {
        king_set_error("This platform lacks the close-from spawn action required to isolate worker descriptors.");
        RETURN_FALSE;
    }
    char path[MAXPATHLEN];
    struct stat st;
    if (php_check_open_basedir(ZSTR_VAL(bootstrap)) || !VCWD_REALPATH(ZSTR_VAL(bootstrap), path) ||
        stat(path, &st) || !S_ISREG(st.st_mode)) {
        king_set_error("The HTTP/3 worker bootstrap must be an existing local file.");
        RETURN_FALSE;
    }
    king_http3_worker_pool *pool = ecalloc(1, sizeof(*pool));
    pool->count = (unsigned)count;
    pool->bootstrap = estrdup(path);
    pool->closefrom_action = closefrom_action;
    pool->max_attempts = king_cluster_config.cluster_restart_crashed_workers ?
        king_cluster_config.cluster_max_restarts_per_worker : 0;
    pool->window_ms = 1000 * MAX(1, MIN(king_cluster_config.cluster_restart_interval_sec, INT_MAX / 1000));
    for (unsigned i = 0; i < pool->count; i++) pool->slots[i].fd = -1;
    for (unsigned i = 0; i < pool->count; i++) {
        if (!king_http3_spawn_worker(&pool->slots[i], path, closefrom_action)) {
            king_server_local_set_errorf("Unable to spawn HTTP/3 worker (errno %d).", errno);
            king_http3_pool_destroy(pool);
            RETURN_FALSE;
        }
    }
    if (!king_http3_workers_ready(pool)) {
        king_set_error("HTTP/3 worker startup failed. Check the CLI configuration and bootstrap.");
        king_http3_pool_destroy(pool);
        RETURN_FALSE;
    }
    runtime->workers = pool;
    RETURN_TRUE;
#else
    king_set_error("HTTP/3 workers require the LSQUIC server backend.");
    RETURN_FALSE;
#endif
}

#if defined(KING_HTTP3_BACKEND_LSQUIC)
static bool king_http3_worker_run(zend_fcall_info call, zend_fcall_info_cache cache)
{
    char ready = KING_HTTP3_WORKER_READY;
    if (!king_http3_worker_transfer(&ready, 1, true)) return false;
    for (;;) {
        uint32_t length_be;
        ssize_t n = recv(KING_HTTP3_IPC_FD, &length_be, sizeof(length_be), 0);
        if (!n) return true;
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || !king_http3_worker_transfer((char *)&length_be + n, sizeof(length_be) - n, false)) return false;
        size_t length = ntohl(length_be);
        if (!length || length > KING_HTTP3_FRAME_LIMIT) return false;
        zend_string *data = zend_string_alloc(length, 0);
        ZSTR_VAL(data)[length] = '\0';
        zval request, result;
        ZVAL_UNDEF(&request);
        ZVAL_UNDEF(&result);
        bool valid = king_http3_worker_transfer(ZSTR_VAL(data), length, false) && king_http3_unpack(data, &request);
        zend_string_release(data);
        if (!valid) {
            zval_ptr_dtor(&request);
            return false;
        }
        call.params = &request;
        call.param_count = 1;
        call.retval = &result;
        zend_result rc = zend_call_function(&call, &cache);
        zval_ptr_dtor(&request);
        if (EG(exception)) {
            if (zend_is_unwind_exit(EG(exception)) || zend_is_graceful_exit(EG(exception))) {
                zval_ptr_dtor(&result);
                return false;
            }
            zend_clear_exception();
            rc = FAILURE;
        }
        if (rc != SUCCESS) {
            zval_ptr_dtor(&result);
            ZVAL_NULL(&result);
        }
        bool sent = king_http3_worker_send_reply(&result);
        zval_ptr_dtor(&result);
        if (!sent) return false;
    }
}
#endif

PHP_FUNCTION(king_http3_server_worker)
{
    zend_string *bootstrap;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_PATH_STR(bootstrap)
    ZEND_PARSE_PARAMETERS_END();
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    struct sockaddr_storage peer;
    socklen_t len = sizeof(peer);
    if (strcmp(sapi_module.name, "cli") != 0 ||
        getpeername(KING_HTTP3_IPC_FD, (struct sockaddr *)&peer, &len) != 0 || peer.ss_family != AF_UNIX ||
        fcntl(KING_HTTP3_IPC_FD, F_SETFD, FD_CLOEXEC) < 0) {
        king_set_error("The HTTP/3 worker requires a private channel from its supervisor.");
        RETURN_FALSE;
    }
    zend_file_handle script;
    zval handler;
    ZVAL_UNDEF(&handler);
    zend_stream_init_filename_ex(&script, bootstrap);
    int rc = zend_execute_scripts(ZEND_REQUIRE, &handler, 1, &script);
    zend_destroy_file_handle(&script);
    zend_fcall_info call;
    zend_fcall_info_cache cache;
    if (rc != SUCCESS || EG(exception) || zend_fcall_info_init(&handler, 0, &call, &cache, NULL, NULL) != SUCCESS) {
        zval_ptr_dtor(&handler);
        if (EG(exception)) RETURN_THROWS();
        zend_value_error("The HTTP/3 worker bootstrap must return a callable");
        RETURN_THROWS();
    }
    bool ok = king_http3_worker_run(call, cache);
    zval_ptr_dtor(&handler);
    if (EG(exception)) RETURN_THROWS();
    RETURN_BOOL(ok);
#else
    king_set_error("HTTP/3 workers require the LSQUIC server backend.");
    RETURN_FALSE;
#endif
}
