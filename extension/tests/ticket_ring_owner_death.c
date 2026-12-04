/* Compile the same ticket storage, initialization and recovery code as king.so.
 * A negative module number isolates this fixture from PHP's live rings. */
#define _GNU_SOURCE
#include "php_king/globals.h"
#include "php_king/constants.h"
#include "php_king/memory_helpers.h"
#include "config/tls_and_crypto/base_layer.h"
#undef snprintf
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/wait.h>

king_globals_t king_globals;
kg_tls_and_crypto_config_t king_tls_and_crypto_config;
#define php_error_docref(doc, level, ...) fprintf(stderr, __VA_ARGS__)
#include "../src/king_init/state.inc"
#include "../src/king_init/ticket_ring.inc"

static void check_ticket(bool present)
{
    uint8_t bytes[KING_MAX_TICKET_SIZE];
    size_t len = sizeof(bytes);
    int got = king_ticket_ring_get(bytes, &len);
    assert(got == present);
    if (got) assert(len == 1 && bytes[0] == 42);
}

int main(void)
{
    alarm(8);
    king_ini_module_number = -(int)getpid();
    king_tls_and_crypto_config.tls_session_ticket_lifetime_sec = 600;
    assert(king_ticket_ring_init() == SUCCESS);
    char name[KING_TICKET_RING_NAME_LEN];
    strcpy(name, king_globals.ticket_ring_name);
    uint8_t ticket = 42;
    king_ticket_ring_put(&ticket, 1);

    /* A child leaving, then opening an independent connection to the ring,
     * must neither unlink the name nor erase its parent's session. */
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        king_ticket_ring_shutdown();
        assert(king_ticket_ring_init() == SUCCESS);
        check_ticket(true);
        king_ticket_ring_shutdown();
        _exit(0);
    }
    int status;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    check_ticket(true);

    int gate[2];
    assert(pipe(gate) == 0);
    pid = fork();
    assert(pid >= 0);
    if (!pid) {
        close(gate[0]);
        assert(king_ticket_ring_lock(king_ticket_ring_shared()) == SUCCESS);
        assert(write(gate[1], "R", 1) == 1);
        for (;;) pause();
    }
    close(gate[1]);
    char ready;
    assert(read(gate[0], &ready, 1) == 1);
    close(gate[0]);
    /* Even a live owner cannot hold a caller indefinitely. */
    check_ticket(false);
    assert(kill(pid, SIGKILL) == 0);
    assert(waitpid(pid, &status, 0) == pid && WIFSIGNALED(status));
    check_ticket(false);
    king_ticket_ring_put(&ticket, 1);
    check_ticket(true);
    king_ticket_ring_shutdown();
    assert(king_ticket_ring_init() == SUCCESS);
    check_ticket(false);
    king_ticket_ring_shutdown();
    assert(shm_unlink(name) == 0);
    return 0;
}
