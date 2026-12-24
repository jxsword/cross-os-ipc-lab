#include "ipc_lab/unix_sockets.h"

#include <errno.h>
#include <string.h>
#include <sys/un.h>
#include <unistd.h>

int ipc_unix_socketpair(int type, int fds[2])
{
    return socketpair(AF_UNIX, type | SOCK_CLOEXEC, 0, fds);
}

int ipc_unix_bind_path(int fd, const char *path)
{
    if (path == NULL) {
        errno = EINVAL;
        return -1;
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    size_t len = strlen(path);
    if (len >= sizeof(addr.sun_path)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(addr.sun_path, path, len + 1);
    (void)unlink(path);
    return bind(fd, (struct sockaddr *)&addr,
                (socklen_t)(offsetof(struct sockaddr_un, sun_path) + len + 1));
}

int ipc_unix_bind_abstract(int fd, const char *name, size_t name_len)
{
    if (name == NULL || name_len == 0 ||
        name_len + 1 >= sizeof(((struct sockaddr_un *)0)->sun_path)) {
        errno = EINVAL;
        return -1;
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    addr.sun_path[0] = '\0';
    memcpy(addr.sun_path + 1, name, name_len);
    return bind(fd, (struct sockaddr *)&addr,
                (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + name_len));
}

int ipc_unix_listen(int fd, int backlog)
{
    return listen(fd, backlog);
}

int ipc_unix_accept4(int listen_fd)
{
    return accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);
}

int ipc_unix_set_passcred(int fd, int on)
{
    int val = on ? 1 : 0;
    return setsockopt(fd, SOL_SOCKET, SO_PASSCRED, &val, sizeof(val));
}
