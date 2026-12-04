/* One synchronous broadcast retains only offsets into the caller's payload.
 * Kernel writes never wait on a recipient; retries share one time/space budget. */
#include <sys/uio.h>
#define KING_WS_PENDING_PEERS 128
#define KING_WS_PENDING_BYTES (16U * 1024 * 1024)
#define KING_WS_BROADCAST_GRACE_MS 20

typedef struct {
    king_ws_state *state;
    size_t offset;
} king_ws_pending_write;

static ssize_t king_ws_write_broadcast(int fd, unsigned char *header, size_t header_len,
    zend_string *payload, size_t offset)
{
    struct iovec vec[2];
    size_t count = 0;
    if (offset < header_len) {
        vec[count++] = (struct iovec){header + offset, header_len - offset};
        offset = 0;
    } else {
        offset -= header_len;
    }
    if (offset < ZSTR_LEN(payload)) {
        vec[count++] = (struct iovec){ZSTR_VAL(payload) + offset, ZSTR_LEN(payload) - offset};
    }
    struct msghdr msg = { .msg_iov = vec, .msg_iovlen = count };
    ssize_t n = sendmsg(fd, &msg, MSG_DONTWAIT | MSG_NOSIGNAL);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
    return n > 0 ? n : -1;
}

static zend_result king_websocket_server_broadcast_internal(
    king_ws_server_object *intern, zend_string *payload, bool is_binary, const char *function_name)
{
    if (intern->closed) {
        king_websocket_server_set_errorf("%s() cannot run on a stopped WebSocket server.", function_name);
        zend_throw_exception_ex(king_ce_runtime_exception, 0, "%s", king_get_error());
        return FAILURE;
    }
    struct pollfd fds[KING_WS_PENDING_PEERS];
    king_ws_pending_write pending[KING_WS_PENDING_PEERS];
    unsigned count = 0;
    size_t outstanding = 0;
    unsigned char header[10];
    size_t header_len = king_websocket_frame_header(header, is_binary ? 2 : 1, ZSTR_LEN(payload), false);
    size_t length = header_len + ZSTR_LEN(payload);
    zval *entry;

    king_websocket_server_registry_prune_closed(intern);
    /* Validate before sending so a caller error cannot leave partial frames. */
    ZEND_HASH_FOREACH_VAL(&intern->connections, entry) {
        king_ws_state *state = Z_PTR_P(entry);
        if (ZSTR_LEN(payload) > (size_t)state->max_payload_size) {
            king_websocket_server_set_errorf("%s() payload size %zu exceeds max_payload_size " ZEND_LONG_FMT ".",
                function_name, ZSTR_LEN(payload), state->max_payload_size);
            zend_throw_exception_ex(king_ce_ws_protocol_error, 0, "%s", king_get_error());
            return FAILURE;
        }
    } ZEND_HASH_FOREACH_END();

    ZEND_HASH_FOREACH_VAL(&intern->connections, entry) {
        king_ws_state *state = Z_PTR_P(entry);
        int fd;
        if (!state->transport_stream ||
            php_stream_cast(state->transport_stream, PHP_STREAM_AS_SOCKETD, (void *)&fd, 0) != SUCCESS) {
            king_websocket_mark_transport_aborted(state);
            continue;
        }
        ssize_t n = king_ws_write_broadcast(fd, header, header_len, payload, 0);
        if (n == (ssize_t)length) continue;
        if (n < 0 || count == KING_WS_PENDING_PEERS || length - (size_t)n > KING_WS_PENDING_BYTES - outstanding) {
            king_websocket_mark_transport_aborted(state);
            continue;
        }
        outstanding += length - (size_t)n;
        fds[count] = (struct pollfd){ .fd = fd, .events = POLLOUT };
        pending[count++] = (king_ws_pending_write){state, (size_t)n};
    } ZEND_HASH_FOREACH_END();

    zend_long end = king_server_http1_now_ms() + KING_WS_BROADCAST_GRACE_MS;
    while (count) {
        zend_long remaining = end - king_server_http1_now_ms();
        if (remaining <= 0) break;
        int ready = poll(fds, count, (int)remaining);
        if (ready < 0 && errno == EINTR) continue;
        if (ready <= 0) break;
        for (unsigned i = count; i-- > 0;) {
            if (!fds[i].revents) continue;
            ssize_t n = (fds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) ? -1 :
                king_ws_write_broadcast(fds[i].fd, header, header_len, payload, pending[i].offset);
            if (n < 0) king_websocket_mark_transport_aborted(pending[i].state);
            else if ((pending[i].offset += (size_t)n) < length) continue;
            count--;
            pending[i] = pending[count];
            fds[i] = fds[count];
        }
    }
    /* A partial frame must never be followed by a newer frame on the same socket. */
    while (count) king_websocket_mark_transport_aborted(pending[--count].state);
    king_websocket_server_registry_prune_closed(intern);
    king_set_error("");
    return SUCCESS;
}
