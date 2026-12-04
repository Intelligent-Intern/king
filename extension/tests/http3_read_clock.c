/* Advance only King's monotonic clock in the isolated PHPT listener.
 * Leave LSQUIC's handshake, retransmission and idle clocks on real time. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int clock_gettime(clockid_t clock, struct timespec *ts)
{
    static int (*real_clock)(clockid_t, struct timespec *);
    if (!real_clock) real_clock = dlsym(RTLD_NEXT, "clock_gettime");
    int rc = real_clock(clock, ts);
    Dl_info info;
    if (rc == 0 && clock == CLOCK_MONOTONIC &&
        dladdr(__builtin_return_address(0), &info) && info.dli_fname &&
        strrchr(info.dli_fname, '/') && !strcmp(strrchr(info.dli_fname, '/'), "/king.so")) {
        const char *marker = getenv("KING_TEST_READ_CLOCK");
        if (marker && access(marker, F_OK) == 0) ts->tv_sec += 61;
    }
    return rc;
}
