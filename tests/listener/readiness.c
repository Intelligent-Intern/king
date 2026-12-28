/* Compile as a CLI-only test module against PHP 8.6 on Linux. */
#include <php.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../../extension/src/server/http3/listener_poll.inc"

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(1); \
} } while (0)

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(check_args, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(check_readiness)
{
    king_listener_poll state = {0};
    int pairs[40][2];
    struct pollfd fds[41] = {{.fd = -1}}; /* TCP-only listener */
    for (int i = 0; i < 40; i++) {
        REQUIRE(!socketpair(AF_UNIX, SOCK_STREAM, 0, pairs[i]));
        fds[i + 1] = (struct pollfd){pairs[i][0], POLLIN, 0};
    }
    for (int i = 0; i < 40; i++) REQUIRE(king_listener_wait(&state, fds, 41, 0) == 0);
    REQUIRE(state.ctx && !fds[0].revents);
    fds[19].events = POLLOUT;
    REQUIRE(king_listener_wait(&state, fds, 41, 10) == 1 && fds[19].revents == POLLOUT);
    fds[19].events = POLLIN;
    REQUIRE(king_listener_wait(&state, fds, 41, 1) == 0 && !fds[19].revents);
    REQUIRE(write(pairs[39][1], "x", 1) == 1);
    REQUIRE(king_listener_wait(&state, fds, 41, 10) == 1 && fds[40].revents == POLLIN);
    for (int i = 0; i < 39; i++) REQUIRE(write(pairs[i][1], "y", 1) == 1);
    for (int i = 0; i < 3; i++) REQUIRE(king_listener_wait(&state, fds, 41, 0) == 40);
    REQUIRE(state.ctx && state.pause && state.additions == 40);
    for (int i = 0; i < 40; i++) {
        char c;
        REQUIRE(read(pairs[i][0], &c, 1) == 1);
    }
    for (int i = 0; i < 40; i++) REQUIRE(king_listener_wait(&state, fds, 41, 0) == 0);
    REQUIRE(state.ctx && !state.pause && state.promotions == 1);

    /* A reordered set must preserve the identity of every registration. */
    struct pollfd saved = fds[1];
    fds[1] = fds[40];
    fds[40] = saved;
    REQUIRE(write(pairs[39][1], "x", 1) == 1);
    REQUIRE(king_listener_wait(&state, fds, 41, 10) == 1 && fds[1].revents == POLLIN);
    REQUIRE(state.additions == 40 && state.promotions == 1);
    char c;
    REQUIRE(read(pairs[39][0], &c, 1) == 1);
    REQUIRE(king_listener_wait(&state, fds, 40, 0) == 0);
    REQUIRE(king_listener_wait(&state, fds, 41, 0) == 0 && state.additions == 41);

    /* Replace the watched endpoint with a new socket at exactly the same fd. */
    int replacement[2];
    REQUIRE(!socketpair(AF_UNIX, SOCK_STREAM, 0, replacement));
    king_listener_forget(&state, pairs[0][0]);
    REQUIRE(dup2(replacement[0], pairs[0][0]) == pairs[0][0]);
    close(replacement[0]);
    close(pairs[0][1]);
    pairs[0][1] = replacement[1];
    REQUIRE(write(pairs[0][1], "r", 1) == 1);
    REQUIRE(king_listener_wait(&state, fds, 41, 10) == 1 && fds[40].revents == POLLIN);
    REQUIRE(read(pairs[0][0], &c, 1) == 1 && c == 'r');
    REQUIRE(state.additions == 42 && state.promotions == 1);

    for (int i = 1; i <= 40; ++i) fds[i].events = POLLOUT;
    for (int i = 0; i < 130; ++i) REQUIRE(king_listener_wait(&state, fds, 41, 0) == 40);
    REQUIRE(!state.ctx);
    for (int i = 1; i <= 40; ++i) fds[i].events = POLLIN;
    saved = fds[1];
    /* Duplicate slots are valid for poll, but epoll rejects the second add. */
    fds[1] = fds[2];
    for (int i = 0; i < 40; i++) REQUIRE(king_listener_wait(&state, fds, 41, 0) == 0);
    REQUIRE(!state.ctx && state.retry && state.failures == 1);
    REQUIRE(write(pairs[1][1], "z", 1) == 1);
    REQUIRE(king_listener_wait(&state, fds, 41, 0) == 2);
    REQUIRE(read(pairs[1][0], &c, 1) == 1);
    fds[1] = saved;
    for (int i = 0; i < 180; ++i) REQUIRE(king_listener_wait(&state, fds, 41, 0) == 0);
    REQUIRE(state.ctx && !state.retry && state.failures == 1);
    king_listener_reset(&state);
    for (int i = 0; i < 40; i++) {
        close(pairs[i][0]);
        close(pairs[i][1]);
    }
}
static const zend_function_entry functions[] = {
    PHP_FE(check_readiness, check_args)
    PHP_FE_END
};
zend_module_entry readiness_module_entry = {
    STANDARD_MODULE_HEADER, "readiness", functions, NULL, NULL, NULL, NULL, NULL,
    "1", STANDARD_MODULE_PROPERTIES
};
ZEND_GET_MODULE(readiness)
