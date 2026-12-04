/* Local syscall fault injection for the first two recipients of the PHPT fixture. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>

ssize_t sendmsg(int fd, const struct msghdr *msg, int flags)
{
    static ssize_t (*real_sendmsg)(int, const struct msghdr *, int);
    static int stalled_fd = -1;
    if (!real_sendmsg) real_sendmsg = dlsym(RTLD_NEXT, "sendmsg");
    if (fd == stalled_fd) {
        errno = EAGAIN;
        return -1;
    }
    if (msg->msg_iovlen == 2 && msg->msg_iov[1].iov_len == 11 &&
        memcmp(msg->msg_iov[1].iov_base, "fanout-text", 11) == 0 &&
        msg->msg_iov[0].iov_len == 2) {
        struct msghdr short_msg = *msg;
        struct iovec one = { msg->msg_iov[0].iov_base, 1 };
        short_msg.msg_iov = &one;
        short_msg.msg_iovlen = 1;
        if (stalled_fd < 0) stalled_fd = fd;
        return real_sendmsg(fd, &short_msg, flags);
    }
    return real_sendmsg(fd, msg, flags);
}
