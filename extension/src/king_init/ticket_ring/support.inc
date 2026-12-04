/*
 * Ticket-ring support helpers. Handles slot shredding, expiry pruning, robust
 * mutex recovery and the small best-effort random fill used to harden ticket
 * zeroization before a slot is reused.
 */

#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#define KING_TICKET_RING_RANDOM_FILL_ARC4RANDOM 1
#elif defined(__linux__)
#define KING_TICKET_RING_RANDOM_FILL_GETRANDOM 1
#else
#define KING_TICKET_RING_RANDOM_FILL_DEV_URANDOM 1
#endif

static void king_best_effort_random_fill(void *buffer, size_t len)
{
#if defined(KING_TICKET_RING_RANDOM_FILL_ARC4RANDOM)
    arc4random_buf(buffer, len);
#elif defined(KING_TICKET_RING_RANDOM_FILL_GETRANDOM)
    unsigned char *cursor = (unsigned char *) buffer;
    size_t offset = 0;

    while (offset < len) {
        ssize_t written = getrandom(cursor + offset, len - offset, 0);

        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }

        offset += (size_t) written;
    }
#else
    unsigned char *cursor = (unsigned char *) buffer;
    size_t offset = 0;
    int fd = open("/dev/urandom", O_RDONLY);

    if (fd < 0) {
        return;
    }

    while (offset < len) {
        ssize_t read_len = read(fd, cursor + offset, len - offset);

        if (read_len < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }

        if (read_len == 0) {
            break;
        }

        offset += (size_t) read_len;
    }

    close(fd);
#endif
}

static void king_ticket_ring_shred_slot(king_ticket_ring_slot_t *slot)
{
    if (slot == NULL) {
        return;
    }

    king_secure_zero(slot->data, sizeof(slot->data));
    king_best_effort_random_fill(slot->data, sizeof(slot->data));
    king_secure_zero(slot->data, sizeof(slot->data));
    slot->len = 0;
    slot->stored_at = 0;
}

static void king_ticket_ring_prune_expired_locked(
    king_ticket_ring_shared_t *ring,
    time_t now
)
{
    uint32_t i;

    if (ring->ttl_seconds <= 0) {
        return;
    }

    for (i = 0; i < ring->capacity; ++i) {
        king_ticket_ring_slot_t *slot = &ring->slots[i];

        if (slot->len == 0 || slot->stored_at == 0) {
            continue;
        }

        if ((zend_long) (now - (time_t) slot->stored_at) <= ring->ttl_seconds) {
            continue;
        }

        king_ticket_ring_shred_slot(slot);
        if (ring->count > 0) {
            ring->count--;
        }
    }
}

static void king_ticket_ring_reset_locked(king_ticket_ring_shared_t *ring)
{
    uint32_t i;

    if (ring == NULL) {
        return;
    }

    for (i = 0; i < KING_TICKET_RING_SLOT_COUNT; ++i) {
        king_ticket_ring_shred_slot(&ring->slots[i]);
    }

    ring->capacity = KING_TICKET_RING_SLOT_COUNT;
    ring->head = 0;
    ring->tail = 0;
    ring->count = 0;
    ring->ttl_seconds = king_tls_and_crypto_config.tls_session_ticket_lifetime_sec;
    ring->initialized = 1;
}

/* glibc exposes PTHREAD_MUTEX_ROBUST as an enum, not a feature macro. */
#if defined(__linux__) && defined(F_OFD_SETLK)
#define KING_TICKET_RING_ROBUST_LINUX 1
#endif

static int64_t king_ticket_ring_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int king_ticket_ring_lock(king_ticket_ring_shared_t *ring)
{
    int rc;

    if (ring == NULL) {
        return FAILURE;
    }

    rc = pthread_mutex_trylock(&ring->lock);
    if (rc == EBUSY) {
        int64_t deadline = king_ticket_ring_now_ms() + 100;
        do {
            usleep(1000);
            rc = pthread_mutex_trylock(&ring->lock);
        } while (rc == EBUSY && king_ticket_ring_now_ms() < deadline);
    }
    if (rc == 0) {
        return SUCCESS;
    }

#ifdef EOWNERDEAD
    if (rc == EOWNERDEAD) {
        king_ticket_ring_reset_locked(ring);
#if defined(KING_TICKET_RING_ROBUST_LINUX) || defined(PTHREAD_MUTEX_ROBUST)
        if (pthread_mutex_consistent(&ring->lock) != 0) {
            pthread_mutex_unlock(&ring->lock);
            return FAILURE;
        }
#else
        pthread_mutex_unlock(&ring->lock);
        return FAILURE;
#endif
        return SUCCESS;
    }
#endif

    return FAILURE;
}

static void king_ticket_ring_unlock(king_ticket_ring_shared_t *ring)
{
    if (ring == NULL) {
        return;
    }

    (void) pthread_mutex_unlock(&ring->lock);
}
