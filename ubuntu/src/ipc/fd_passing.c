#include "ipc_lab/fd_passing.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef SCM_MAX_FD
#define SCM_MAX_FD 253
#endif

static int ipc_fd_send_multi(int sock, const int *fds, int nfds,
                             const void *data, size_t len)
{
    if (sock < 0 || fds == NULL || nfds <= 0 || nfds > SCM_MAX_FD) {
        errno = EINVAL;
        return -1;
    }
    /* STREAM requires at least one byte of real data alongside ancillary data. */
    unsigned char byte = 0x5A;
    if (data == NULL || len == 0) {
        data = &byte;
        len = 1;
    }
    char cbuf[CMSG_SPACE(sizeof(int) * SCM_MAX_FD)];
    memset(cbuf, 0, sizeof(cbuf));
    struct iovec iov = { .iov_base = (void *)data, .iov_len = len };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = CMSG_SPACE(sizeof(int) * nfds);
    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int) * (size_t)nfds);
    memcpy(CMSG_DATA(cmsg), fds, sizeof(int) * (size_t)nfds);
    msg.msg_controllen = cmsg->cmsg_len;
    return (int)sendmsg(sock, &msg, MSG_NOSIGNAL);
}

int ipc_fd_send(int sock, int fd_to_send, const void *data, size_t len)
{
    return ipc_fd_send_multi(sock, &fd_to_send, 1, data, len);
}

int ipc_fd_send_two(int sock, int fd1, int fd2, const void *data, size_t len)
{
    int fds[2] = { fd1, fd2 };
    return ipc_fd_send_multi(sock, fds, 2, data, len);
}

ssize_t ipc_fd_recv(int sock, int *received_fds, int max_fds, int *out_count,
                    void *data, size_t data_cap, int *out_msgflags)
{
    /* Reserve room for automatic SCM_CREDENTIALS when SO_PASSCRED is enabled. */
    size_t cbuf_cap = CMSG_SPACE(sizeof(struct ucred)) +
                      CMSG_SPACE(sizeof(int) * (size_t)(max_fds > 0 ? max_fds : 1));
    return ipc_fd_recv_with_cmsg_cap(sock, received_fds, max_fds, out_count,
                                     data, data_cap, out_msgflags, cbuf_cap);
}

ssize_t ipc_fd_recv_with_cmsg_cap(int sock, int *received_fds, int max_fds,
                                  int *out_count, void *data, size_t data_cap,
                                  int *out_msgflags, size_t cmsg_cap)
{
    if (sock < 0 || data == NULL || data_cap == 0 || out_count == NULL) {
        errno = EINVAL;
        return -1;
    }
    size_t cbuf_cap = cmsg_cap;
    char *cbuf = calloc(1, cbuf_cap);
    if (cbuf == NULL) {
        return -1;
    }
    struct iovec iov = { .iov_base = data, .iov_len = data_cap };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = cbuf_cap;

    ssize_t n = recvmsg(sock, &msg, 0);
    int saved = errno;
    if (out_msgflags != NULL) {
        *out_msgflags = msg.msg_flags;
    }
    *out_count = 0;
    if (n >= 0) {
        for (struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg); cmsg != NULL;
             cmsg = CMSG_NXTHDR(&msg, cmsg)) {
            if (cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS) {
                continue;
            }
            size_t payload = cmsg->cmsg_len - CMSG_LEN(0);
            int count = (int)(payload / sizeof(int));
            for (int i = 0; i < count && *out_count < max_fds; ++i) {
                int fd = -1;
                memcpy(&fd, CMSG_DATA(cmsg) + (size_t)i * sizeof(int), sizeof(fd));
                received_fds[(*out_count)++] = fd;
            }
        }
    }
    free(cbuf);
    errno = saved;
    return n;
}

int ipc_creds_send(int sock, pid_t pid, uid_t uid, gid_t gid)
{
    struct ucred uc = { .pid = pid, .uid = uid, .gid = gid };
    char cbuf[CMSG_SPACE(sizeof(uc))];
    memset(cbuf, 0, sizeof(cbuf));
    unsigned char byte = 0x43;
    struct iovec iov = { .iov_base = &byte, .iov_len = 1 };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = sizeof(cbuf);
    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_CREDENTIALS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(uc));
    memcpy(CMSG_DATA(cmsg), &uc, sizeof(uc));
    msg.msg_controllen = cmsg->cmsg_len;
    return (int)sendmsg(sock, &msg, MSG_NOSIGNAL);
}

int ipc_creds_recv(int sock, struct ucred *out)
{
    if (out == NULL) {
        errno = EINVAL;
        return -1;
    }
    char cbuf[CMSG_SPACE(sizeof(struct ucred))];
    memset(cbuf, 0, sizeof(cbuf));
    unsigned char byte = 0;
    struct iovec iov = { .iov_base = &byte, .iov_len = 1 };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = sizeof(cbuf);
    ssize_t n = recvmsg(sock, &msg, 0);
    if (n < 0) {
        return -1;
    }
    for (struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg); cmsg != NULL;
         cmsg = CMSG_NXTHDR(&msg, cmsg)) {
        if (cmsg->cmsg_level == SOL_SOCKET && cmsg->cmsg_type == SCM_CREDENTIALS &&
            cmsg->cmsg_len >= CMSG_LEN(sizeof(struct ucred))) {
            memcpy(out, CMSG_DATA(cmsg), sizeof(struct ucred));
            return 0;
        }
    }
    errno = ENODATA;
    return -1;
}

int ipc_peer_cred(int sock, struct ucred *out)
{
    if (out == NULL) {
        errno = EINVAL;
        return -1;
    }
    socklen_t len = sizeof(*out);
    return getsockopt(sock, SOL_SOCKET, SO_PEERCRED, out, &len);
}
