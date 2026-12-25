#include "ipc_lab/af_unix_ipc.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/ucred.h>
#include <unistd.h>

int ipc_unix_socketpair_stream(int sv[2])
{
    return socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
}

int ipc_unix_socketpair_dgram(int sv[2])
{
    return socketpair(AF_UNIX, SOCK_DGRAM, 0, sv);
}

static int ipc_unix_new_socket(int type)
{
    return socket(AF_UNIX, type, 0);
}

static socklen_t ipc_unix_fill_addr(struct sockaddr_un *addr, const char *path)
{
    size_t n = strlen(path);

    memset(addr, 0, sizeof(*addr));
    addr->sun_family = AF_UNIX;
    memcpy(addr->sun_path, path, n + 1);
    return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + n + 1);
}

int ipc_unix_listen_stream(const char *path, int backlog)
{
    struct sockaddr_un addr;
    int fd;
    socklen_t alen;

    if (path == NULL || path[0] == '\0' || strlen(path) >= sizeof(addr.sun_path)) {
        errno = EINVAL;
        return -1;
    }
    (void)unlink(path);
    fd = ipc_unix_new_socket(SOCK_STREAM);
    if (fd < 0) {
        return -1;
    }
    alen = ipc_unix_fill_addr(&addr, path);
    if (bind(fd, (const struct sockaddr *)&addr, alen) != 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    if (listen(fd, backlog) != 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

int ipc_unix_bind_dgram(const char *path)
{
    struct sockaddr_un addr;
    int fd;
    socklen_t alen;

    if (path == NULL || path[0] == '\0' || strlen(path) >= sizeof(addr.sun_path)) {
        errno = EINVAL;
        return -1;
    }
    (void)unlink(path);
    fd = ipc_unix_new_socket(SOCK_DGRAM);
    if (fd < 0) {
        return -1;
    }
    alen = ipc_unix_fill_addr(&addr, path);
    if (bind(fd, (const struct sockaddr *)&addr, alen) != 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

int ipc_unix_accept(int lfd)
{
    return accept(lfd, NULL, NULL);
}

int ipc_unix_connect_stream(const char *path)
{
    struct sockaddr_un addr;
    int fd;
    socklen_t alen;

    if (path == NULL || path[0] == '\0' || strlen(path) >= sizeof(addr.sun_path)) {
        errno = EINVAL;
        return -1;
    }
    fd = ipc_unix_new_socket(SOCK_STREAM);
    if (fd < 0) {
        return -1;
    }
    alen = ipc_unix_fill_addr(&addr, path);
    if (connect(fd, (const struct sockaddr *)&addr, alen) != 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

int ipc_unix_dgram_send_to(int fd, const char *path, const void *buf, size_t len)
{
    struct sockaddr_un addr;
    socklen_t alen;
    ssize_t n;

    if (path == NULL || path[0] == '\0' || strlen(path) >= sizeof(addr.sun_path)) {
        errno = EINVAL;
        return -1;
    }
    alen = ipc_unix_fill_addr(&addr, path);
    n = sendto(fd, buf, len, 0, (const struct sockaddr *)&addr, alen);
    return (n == (ssize_t)len) ? 0 : -1;
}

int ipc_unix_send_fd(int sock, int fd)
{
    struct msghdr msg;
    struct iovec iov;
    char payload[1] = {'F'};
    struct cmsghdr *cmsg;
    union {
        char buf[CMSG_SPACE(sizeof(int))];
        struct cmsghdr align;
    } ctl;

    memset(&msg, 0, sizeof(msg));
    memset(&ctl, 0, sizeof(ctl));
    iov.iov_base = payload;
    iov.iov_len = sizeof(payload);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = ctl.buf;
    msg.msg_controllen = sizeof(ctl.buf);
    cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cmsg), &fd, sizeof(int));
    return (sendmsg(sock, &msg, 0) == 1) ? 0 : -1;
}

int ipc_unix_recv_fd(int sock, int *out_fd)
{
    struct msghdr msg;
    struct iovec iov;
    char payload[64];
    struct cmsghdr *cmsg;
    union {
        char buf[CMSG_SPACE(sizeof(int))];
        struct cmsghdr align;
    } ctl;
    ssize_t n;

    if (out_fd == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(&msg, 0, sizeof(msg));
    memset(&ctl, 0, sizeof(ctl));
    iov.iov_base = payload;
    iov.iov_len = sizeof(payload);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = ctl.buf;
    msg.msg_controllen = sizeof(ctl.buf);
    n = recvmsg(sock, &msg, 0);
    if (n < 1) {
        return -1;
    }
    for (cmsg = CMSG_FIRSTHDR(&msg); cmsg != NULL; cmsg = CMSG_NXTHDR(&msg, cmsg)) {
        if (cmsg->cmsg_level == SOL_SOCKET && cmsg->cmsg_type == SCM_RIGHTS &&
            cmsg->cmsg_len >= CMSG_LEN(sizeof(int))) {
            memcpy(out_fd, CMSG_DATA(cmsg), sizeof(int));
            return 0;
        }
    }
    errno = EINVAL; /* 无 fd 附带 */
    return -1;
}

int ipc_unix_peer_ids(int sock, pid_t *pid, uid_t *uid, gid_t *gid)
{
    struct unpcbid peid;
    socklen_t len = sizeof(peid);

    if (getsockopt(sock, SOL_LOCAL, LOCAL_PEEREID, &peid, &len) == 0) {
        if (pid != NULL) {
            *pid = peid.unp_pid;
        }
        if (uid != NULL) {
            *uid = peid.unp_uid;
        }
        if (gid != NULL) {
            *gid = peid.unp_gid;
        }
        return 0;
    }
    /* 回退：LOCAL_PEERCRED（struct xucred；macOS 无 SO_PEERCRED，cr_pid 视系统版本） */
    {
        struct xucred cred;
        socklen_t clen = sizeof(cred);

        if (getsockopt(sock, SOL_LOCAL, LOCAL_PEERCRED, &cred, &clen) == 0) {
            if (pid != NULL) {
                *pid = -1; /* xucred 路径不保证可得 pid */
            }
            if (uid != NULL) {
                *uid = cred.cr_uid;
            }
            if (gid != NULL) {
                *gid = cred.cr_groups[0];
            }
            return 0;
        }
    }
    return -1;
}
