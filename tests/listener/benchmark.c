/* CLI-only Linux microbenchmark. Keep TCP connect and accept outside timing. */
#include <php.h>
#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>
#include "../../extension/src/server/http3/listener_poll.inc"

enum { PEERS = 64, SAMPLES = 10000, WARMUP = 100, ROUNDS = 5 };
enum workload { IDLE_POOL, ROTATE, BURST, BUSY, CHURN };
static const char *names[] = {"one", "rotate", "burst", "all", "replace"};
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int64_t nanos(clockid_t clock)
{
    struct timespec t;
    CHECK(clock_gettime(clock, &t) == 0);
    return t.tv_sec * INT64_C(1000000000) + t.tv_nsec;
}

static int compare_ns(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

static void sample(const int *sockets, enum workload workload, int round, bool adaptive)
{
    king_listener_poll state = {0};
    struct pollfd fds[PEERS];
    int64_t times[SAMPLES], start = 0;
    int first = 0;
    for (int tick = -WARMUP; tick < SAMPLES; tick++) {
        int step = tick + WARMUP;
        unsigned active = workload == BUSY || (workload == BURST && step % 40 < 3) ? PEERS : 1;
        unsigned writer = workload == ROTATE ? step % PEERS : 0;
        if (!tick) start = nanos(CLOCK_THREAD_CPUTIME_ID);
        int64_t begin = nanos(CLOCK_MONOTONIC_RAW);
        if (workload == CHURN && step % 40 == 0) {
            /* Rotate through 65 established sockets. Exactly one leaves the set. */
            if (adaptive) king_listener_forget(&state, sockets[first]);
            first = (first + 1) % (PEERS + 1);
        }
        for (unsigned j = 0; j < PEERS; j++) {
            short mask = POLLIN | ((active == PEERS || j == writer) ? POLLOUT : 0);
            fds[j] = (struct pollfd){sockets[(first + j) % (PEERS + 1)], mask, 0};
        }
        int got = adaptive ? king_listener_wait(&state, fds, PEERS, 0) : poll(fds, PEERS, 0);
        CHECK(got == (int)active);
        for (unsigned j = 0; j < PEERS; j++) CHECK(fds[j].revents == (fds[j].events & POLLOUT));
        if (tick >= 0) times[tick] = nanos(CLOCK_MONOTONIC_RAW) - begin;
    }
    double cpu = (nanos(CLOCK_THREAD_CPUTIME_ID) - start) / (1000.0 * SAMPLES);
    qsort(times, SAMPLES, sizeof(*times), compare_ns);
    printf("%d,%s,%s,%.3f,%.3f,%.3f,%u,%u,%u\n", round, names[workload],
           adaptive ? "adaptive" : "direct", cpu, times[SAMPLES / 2] / 1000.,
           times[SAMPLES * 99 / 100] / 1000., state.promotions, state.additions, state.failures);
    CHECK(!state.failures);
    king_listener_reset(&state);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(bench_args, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(bench_listener)
{
    int clients[PEERS + 1], sockets[PEERS + 1];
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(addr);
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(listener >= 0 && !bind(listener, (void *)&addr, len) && !listen(listener, 8));
    CHECK(!getsockname(listener, (void *)&addr, &len));
    for (unsigned i = 0; i <= PEERS; i++) {
        clients[i] = socket(AF_INET, SOCK_STREAM, 0);
        CHECK(clients[i] >= 0 && !connect(clients[i], (void *)&addr, len));
        sockets[i] = accept(listener, NULL, NULL);
        CHECK(sockets[i] >= 0);
    }
    close(listener);
    puts("round,workload,mode,cpu_us,p50_us,p99_us,contexts,registrations,failures");
    for (int round = 1; round <= ROUNDS; round++) {
        for (int w = IDLE_POOL; w <= CHURN; w++) {
            sample(sockets, w, round, round % 2);
            sample(sockets, w, round, !(round % 2));
        }
    }
    for (unsigned i = 0; i <= PEERS; i++) {
        close(sockets[i]);
        close(clients[i]);
    }
}
static const zend_function_entry functions[] = {
    PHP_FE(bench_listener, bench_args)
    PHP_FE_END
};
zend_module_entry listener_bench_module_entry = {
    STANDARD_MODULE_HEADER, "listener_bench", functions, NULL, NULL, NULL, NULL, NULL,
    "1", STANDARD_MODULE_PROPERTIES
};
ZEND_GET_MODULE(listener_bench)
