#include "ipc_lab/inet_sockets.h"
#include "ipc_lab/common.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int ipc_inet_listen(int family, uint16_t *port_out)
{
    if (family != AF_INET && family != AF_INET6) {
        errno = EAFNOSUPPORT;
        return -1;
    }
    int fd = socket(family, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }
    int on = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (family == AF_INET) {
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
            listen(fd, 8) != 0) {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        socklen_t len = sizeof(addr);
        if (getsockname(fd, (struct sockaddr *)&addr, &len) != 0) {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        *port_out = ntohs(addr.sin_port);
    } else {
        struct sockaddr_in6 addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin6_family = AF_INET6;
        addr.sin6_addr = in6addr_loopback;
        addr.sin6_port = 0;
        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
            listen(fd, 8) != 0) {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        socklen_t len = sizeof(addr);
        if (getsockname(fd, (struct sockaddr *)&addr, &len) != 0) {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        *port_out = ntohs(addr.sin6_port);
    }
    return fd;
}

int ipc_inet_connect(int family, uint16_t port)
{
    int fd = socket(family, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }
    if (family == AF_INET) {
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(port);
        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            int saved = errno; close(fd); errno = saved; return -1;
        }
    } else {
        struct sockaddr_in6 addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin6_family = AF_INET6;
        addr.sin6_addr = in6addr_loopback;
        addr.sin6_port = htons(port);
        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            int saved = errno; close(fd); errno = saved; return -1;
        }
    }
    return fd;
}

int ipc_inet_send_frame(int fd, const void *data, size_t len)
{
    unsigned char hdr[4];
    hdr[0] = (unsigned char)((len >> 24) & 0xff);
    hdr[1] = (unsigned char)((len >> 16) & 0xff);
    hdr[2] = (unsigned char)((len >> 8) & 0xff);
    hdr[3] = (unsigned char)(len & 0xff);
    if (ipc_lab_write_exact(fd, hdr, sizeof(hdr)) != 4) {
        return -1;
    }
    return ipc_lab_write_exact(fd, data, len) == (ssize_t)len ? 0 : -1;
}

ssize_t ipc_inet_recv_frame(int fd, void *buf, size_t cap)
{
    unsigned char hdr[4];
    if (ipc_lab_read_exact(fd, hdr, sizeof(hdr)) != 4) {
        return -1;
    }
    size_t len = ((size_t)hdr[0] << 24) | ((size_t)hdr[1] << 16) |
                 ((size_t)hdr[2] << 8) | (size_t)hdr[3];
    if (len > cap) {
        errno = EMSGSIZE;
        return -1;
    }
    return ipc_lab_read_exact(fd, buf, len);
}
