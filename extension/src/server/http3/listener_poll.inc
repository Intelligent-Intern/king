/* Each persistent listener owns its wait context, never the watched sockets.
 * Keep the positional pollfd contract shared by UDP, workers and TCP. */
#if PHP_VERSION_ID >= 80600 && defined(__linux__) && defined(HAVE_EPOLL)
#include <main/php_poll.h>
#define KING_ADAPTIVE_POLL 1

enum {
    KING_POLL_MIN_SLOTS = 32,
    KING_POLL_WARMUP = 32,
    KING_POLL_RESUME = 8,
    KING_POLL_RETIRE = 128
};

typedef struct {
    php_poll_ctx *ctx;
    struct pollfd *slots;
    php_poll_event *ready;
    HashTable by_fd;
    unsigned count, sparse, pause, retry;
    unsigned promotions, pauses, failures, additions;
} king_listener_poll;

static void king_listener_reset(king_listener_poll *p)
{
    if (p->ctx) {
        php_poll_destroy(p->ctx);
        zend_hash_destroy(&p->by_fd);
    }
    if (p->slots) efree(p->slots);
    if (p->ready) efree(p->ready);
    p->ctx = NULL;
    p->slots = NULL;
    p->ready = NULL;
    p->count = p->sparse = p->pause = p->retry = 0;
}

static void king_listener_backoff(king_listener_poll *p)
{
    king_listener_reset(p);
    p->failures++;
    p->retry = KING_POLL_RETIRE;
}

/* Forget the old file description before close, even during direct polling.
 * A new socket may reuse the same number before the next wait. */
static void king_listener_forget(king_listener_poll *p, int fd)
{
    if (!p->ctx || fd < 0) return;
    struct pollfd *slot = zend_hash_index_find_ptr(&p->by_fd, fd);
    if (!slot) return;
    if (php_poll_remove(p->ctx, fd) != SUCCESS) {
        king_listener_backoff(p);
        return;
    }
    slot->fd = -1;
    zend_hash_index_del(&p->by_fd, fd);
}

static uint32_t king_listener_interest(short mask)
{
    return ((mask & POLLIN) ? PHP_POLL_READ : 0) |
           ((mask & POLLOUT) ? PHP_POLL_WRITE : 0);
}

/* Reindex the compact poll array only when membership or order changes.
 * Tokens identify descriptors, so shifting positions costs no epoll_ctl. */
static bool king_listener_reindex(king_listener_poll *p, struct pollfd *fds, unsigned n)
{
    struct pollfd *next = safe_emalloc(n, sizeof(*next), 0);
    memcpy(next, fds, n * sizeof(*next));
    HashTable index;
    zend_hash_init(&index, n, NULL, NULL, 0);
    zend_hash_real_init_mixed(&index);
    for (unsigned i = 0; i < n; i++) {
        int fd = next[i].fd;
        if (fd < 0) continue;
        if (!zend_hash_index_add_ptr(&index, fd, &next[i])) goto fail;
        struct pollfd *old = zend_hash_index_find_ptr(&p->by_fd, fd);
        if (old) {
            next[i].events = old->events;
        } else {
            if (php_poll_add(p->ctx, fd, king_listener_interest(next[i].events),
                             (void *)((uintptr_t)fd + 1)) != SUCCESS) goto fail;
            p->additions++;
        }
    }
    for (unsigned i = 0; i < p->count; i++) {
        int fd = p->slots[i].fd;
        if (fd >= 0 && !zend_hash_index_exists(&index, fd) &&
            php_poll_remove(p->ctx, fd) != SUCCESS) goto fail;
    }
    zend_hash_destroy(&p->by_fd);
    p->by_fd = index;
    if (p->slots) efree(p->slots);
    p->slots = next;
    p->ready = safe_erealloc(p->ready, n, sizeof(*p->ready), 0);
    p->count = n;
    return true;
fail:
    zend_hash_destroy(&index);
    efree(next);
    return false;
}

static bool king_listener_start(king_listener_poll *p, unsigned n)
{
    p->ctx = php_poll_create(PHP_POLL_BACKEND_EPOLL, 0);
    if (!p->ctx) return false;
    zend_hash_init(&p->by_fd, n, NULL, NULL, 0);
    return php_poll_set_max_events_hint(p->ctx, n) == SUCCESS &&
           php_poll_init(p->ctx) == SUCCESS &&
           php_poll_get_backend_type(p->ctx) == PHP_POLL_BACKEND_EPOLL;
}

static int king_listener_direct(king_listener_poll *p, struct pollfd *fds, unsigned n, int ms)
{
    int rc = poll(fds, n, ms);
    if (rc < 0) return rc;
    p->sparse = (unsigned)rc * 8 <= n ? p->sparse + 1 : 0;
    if (p->ctx && ++p->pause >= KING_POLL_RETIRE) king_listener_reset(p);
    return rc;
}

static int king_listener_wait(king_listener_poll *p, struct pollfd *fds, unsigned n, int ms)
{
    if (n < KING_POLL_MIN_SLOTS) {
        if (p->ctx || p->sparse) king_listener_reset(p);
        return poll(fds, n, ms);
    }
    if (p->retry) {
        p->retry--;
        return poll(fds, n, ms);
    }
    if (!p->ctx) {
        if (p->sparse < KING_POLL_WARMUP) return king_listener_direct(p, fds, n, ms);
        if (!king_listener_start(p, n)) goto fallback;
        p->promotions++;
    } else if (p->pause && p->sparse < KING_POLL_RESUME) {
        return king_listener_direct(p, fds, n, ms);
    }

    /* Count changes before modifying anything. A burst of write-interest
     * changes is cheaper as one direct poll than many epoll_ctl calls. */
    unsigned edits = 0;
    bool changed = p->count != n;
    if (!changed) {
        for (unsigned i = 0; i < n; i++) {
            if (fds[i].fd != p->slots[i].fd) { changed = true; break; }
            edits += fds[i].events != p->slots[i].events;
            fds[i].revents = 0;
        }
    }
    if (changed) {
        if (!king_listener_reindex(p, fds, n)) goto fallback;
        edits = 1;
    } else if (edits > n / 8 && !p->pause) {
        p->pauses++;
        p->sparse = 0;
        return king_listener_direct(p, fds, n, ms);
    }
    p->pause = 0;
    if (edits) {
        for (unsigned i = 0; i < n; i++) {
            fds[i].revents = 0;
            int fd = fds[i].fd;
            if (fd < 0 || p->slots[i].events == fds[i].events) continue;
            if (php_poll_modify(p->ctx, fd, king_listener_interest(fds[i].events),
                                (void *)((uintptr_t)fd + 1)) != SUCCESS) goto fallback;
            p->slots[i].events = fds[i].events;
        }
    }
    struct timespec timeout = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
    int rc = php_poll_wait(p->ctx, p->ready, n, ms < 0 ? NULL : &timeout);
    if (rc < 0) {
        if (php_poll_get_error(p->ctx) == PHP_POLL_ERR_INTERRUPTED) {
            errno = EINTR;
            return -1;
        }
        ms = 0;
        goto fallback;
    }
    for (int j = 0; j < rc; j++) {
        uintptr_t token = (uintptr_t)p->ready[j].data;
        struct pollfd *slot = zend_hash_index_find_ptr(&p->by_fd, token - 1);
        if (!slot || fds[slot - p->slots].revents) { ms = 0; goto fallback; }
        uint32_t e = p->ready[j].revents;
        fds[slot - p->slots].revents = ((e & PHP_POLL_READ) ? POLLIN : 0) |
            ((e & PHP_POLL_WRITE) ? POLLOUT : 0) | ((e & PHP_POLL_ERROR) ? POLLERR : 0) |
            ((e & PHP_POLL_HUP) ? POLLHUP : 0);
    }
    if ((unsigned)rc * 4 >= n) {
        p->pauses++;
        p->pause = 1;
        p->sparse = 0;
    }
    return rc;
fallback:
    king_listener_backoff(p);
    return poll(fds, n, ms);
}
#else
typedef struct { bool unused; } king_listener_poll;
#define king_listener_reset(p) ((void)(p))
#define king_listener_forget(p, fd) ((void)(p))
#define king_listener_wait(p, fds, n, ms) poll((fds), (n), (ms))
#endif
