/* Only the first byte of a reply can carry a descriptor. The listener
 * closes it on every error path, including cancellation before dispatch. */
typedef union {
    struct cmsghdr align;
    char data[CMSG_SPACE(sizeof(int))];
} king_descriptor_control;

static ssize_t king_worker_receive_prefix(king_http3_worker *w)
{
    struct iovec vec = {(char *)&w->length_be + w->prefix_read, sizeof(w->length_be) - w->prefix_read};
    king_descriptor_control control;
    struct msghdr msg = {0};
    msg.msg_iov = &vec;
    msg.msg_iovlen = 1;
    msg.msg_control = control.data;
    msg.msg_controllen = sizeof(control.data);
    int flags = 0;
#ifdef MSG_CMSG_CLOEXEC
    flags = MSG_CMSG_CLOEXEC;
#endif
    ssize_t n = recvmsg(w->fd, &msg, flags);
    if (n <= 0) return n;
    bool valid = !(msg.msg_flags & MSG_CTRUNC);
    for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) { valid = false; continue; }
        size_t count = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (size_t i = 0; i < count; ++i) {
            int fd;
            memcpy(&fd, (char *)CMSG_DATA(c) + i * sizeof(fd), sizeof(fd));
            if (w->prefix_read || w->has_source || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
                close(fd);
                valid = false;
            } else {
                w->has_source = true;
                w->source_fd = fd;
            }
        }
    }
    return valid ? n : 0;
}

static int king_worker_source_fd(zval *value, bool socket)
{
    if (Z_TYPE_P(value) != IS_RESOURCE) return -1;
    zend_resource *res = Z_RES_P(value);
    if (res->type != php_file_le_stream()) return -1;
    php_stream *stream = res->ptr;
    if (!stream || stream->readfilters.head || stream->writefilters.head ||
            stream->readpos != stream->writepos) return -1;
    int fd = -1;
    struct stat st;
    if (!socket && !php_stream_is(stream, PHP_STREAM_IS_STDIO)) return -1;
    if (php_stream_cast(stream, PHP_STREAM_AS_FD_FOR_SELECT, (void **)&fd, 0) != SUCCESS ||
            fd < 0 || fstat(fd, &st) || (socket ? !S_ISSOCK(st.st_mode) : !S_ISREG(st.st_mode))) return -1;
    return fd;
}
