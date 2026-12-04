/* Test-only fault injection: make the first UDP send temporarily unavailable. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

ssize_t sendmsg(int fd, const struct msghdr *msg, int flags)
{
    static ssize_t (*real_sendmsg)(int, const struct msghdr *, int);
    static int injected;

    if (!injected) {
        const char *marker = getenv("KING_TEST_EAGAIN_MARKER");
        injected = 1;
        if (marker != NULL) {
            int marker_fd = open(marker, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (marker_fd >= 0) {
                (void) write(marker_fd, "1", 1);
                close(marker_fd);
            }
        }
        errno = EAGAIN;
        return -1;
    }
    if (real_sendmsg == NULL) {
        real_sendmsg = dlsym(RTLD_NEXT, "sendmsg");
        if (real_sendmsg == NULL) {
            errno = ENOSYS;
            return -1;
        }
    }
    return real_sendmsg(fd, msg, flags);
}
