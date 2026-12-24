#include "ipc_lab/winsock_ipc.h"

#include "ipc_lab/error.h"

BOOL ipc_winsock_init(DWORD *err_out)
{
    WSADATA wsa;
    int rc;

    SetLastError(0);
    rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) {
        if (err_out != NULL) {
            *err_out = (DWORD)rc;
        }
        return FALSE;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

void ipc_winsock_cleanup(void)
{
    WSACleanup();
}

static BOOL ipc_wait_readable(SOCKET s, DWORD timeout_ms, DWORD *err_out)
{
    fd_set fds;
    struct timeval tv;
    int rc;

    FD_ZERO(&fds);
    FD_SET(s, &fds);
    tv.tv_sec = (long)(timeout_ms / 1000);
    tv.tv_usec = (long)((timeout_ms % 1000) * 1000);
    SetLastError(0);
    rc = select((int)s + 1, &fds, NULL, NULL, &tv);
    if (rc == 0) {
        if (err_out != NULL) {
            *err_out = WSAETIMEDOUT;
        }
        return FALSE;
    }
    if (rc == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return FALSE;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

SOCKET ipc_tcp_listen(int family, WORD *port_out, DWORD *err_out)
{
    SOCKET s;
    union {
        struct sockaddr_in v4;
        struct sockaddr_in6 v6;
    } addr;
    int addr_len;

    if (!ipc_winsock_init(err_out)) {
        return INVALID_SOCKET;
    }
    s = socket(family, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return INVALID_SOCKET;
    }
    {
        int one = 1;

        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one,
                   sizeof(one));
    }
    ZeroMemory(&addr, sizeof(addr));
    if (family == AF_INET) {
        addr.v4.sin_family = AF_INET;
        addr.v4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.v4.sin_port = 0;
        addr_len = (int)sizeof(addr.v4);
    } else {
        addr.v6.sin6_family = AF_INET6;
        addr.v6.sin6_addr = in6addr_loopback;
        addr.v6.sin6_port = 0;
        addr_len = (int)sizeof(addr.v6);
    }
    if (bind(s, (struct sockaddr *)&addr, addr_len) == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        closesocket(s);
        return INVALID_SOCKET;
    }
    if (getsockname(s, (struct sockaddr *)&addr, &addr_len) == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        closesocket(s);
        return INVALID_SOCKET;
    }
    if (listen(s, SOMAXCONN) == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        closesocket(s);
        return INVALID_SOCKET;
    }
    if (port_out != NULL) {
        if (family == AF_INET) {
            *port_out = addr.v4.sin_port;
        } else {
            *port_out = addr.v6.sin6_port;
        }
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return s;
}

SOCKET ipc_tcp_accept(SOCKET listen_socket, DWORD timeout_ms, DWORD *err_out)
{
    if (listen_socket == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = WSAENOTSOCK;
        }
        return INVALID_SOCKET;
    }
    if (!ipc_wait_readable(listen_socket, timeout_ms, err_out)) {
        return INVALID_SOCKET;
    }
    SetLastError(0);
    return accept(listen_socket, NULL, NULL);
}

SOCKET ipc_tcp_connect(int family, WORD port, DWORD timeout_ms, DWORD *err_out)
{
    SOCKET s;
    union {
        struct sockaddr_in v4;
        struct sockaddr_in6 v6;
    } addr;
    int addr_len;

    s = socket(family, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return INVALID_SOCKET;
    }
    ZeroMemory(&addr, sizeof(addr));
    if (family == AF_INET) {
        addr.v4.sin_family = AF_INET;
        addr.v4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.v4.sin_port = port;
        addr_len = (int)sizeof(addr.v4);
    } else {
        addr.v6.sin6_family = AF_INET6;
        addr.v6.sin6_addr = in6addr_loopback;
        addr.v6.sin6_port = port;
        addr_len = (int)sizeof(addr.v6);
    }
    if (connect(s, (struct sockaddr *)&addr, addr_len) == SOCKET_ERROR) {
        DWORD code = (DWORD)WSAGetLastError();
        closesocket(s);
        if (err_out != NULL) {
            *err_out = code;
        }
        return INVALID_SOCKET;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return s;
}

BOOL ipc_udp_bind(SOCKET *out, int family, DWORD *err_out)
{
    SOCKET s;
    union {
        struct sockaddr_in v4;
        struct sockaddr_in6 v6;
    } addr;
    int addr_len;

    if (out == NULL) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    *out = INVALID_SOCKET;
    s = socket(family, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return FALSE;
    }
    ZeroMemory(&addr, sizeof(addr));
    if (family == AF_INET) {
        addr.v4.sin_family = AF_INET;
        addr.v4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.v4.sin_port = 0;
        addr_len = (int)sizeof(addr.v4);
    } else {
        addr.v6.sin6_family = AF_INET6;
        addr.v6.sin6_addr = in6addr_loopback;
        addr.v6.sin6_port = 0;
        addr_len = (int)sizeof(addr.v6);
    }
    if (bind(s, (struct sockaddr *)&addr, addr_len) == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        closesocket(s);
        return FALSE;
    }
    *out = s;
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

BOOL ipc_send_all(SOCKET s, const void *buf, DWORD len, DWORD timeout_ms,
                  DWORD *err_out)
{
    const unsigned char *p = (const unsigned char *)buf;
    DWORD off = 0;

    while (off < len) {
        int n = send(s, (const char *)(p + off), (int)(len - off),
                     (timeout_ms == INFINITE) ? 0 : 0);

        if (n == SOCKET_ERROR) {
            DWORD code = (DWORD)WSAGetLastError();

            if (code == WSAEWOULDBLOCK) {
                if (!ipc_wait_readable(s, timeout_ms, err_out)) {
                    return FALSE;
                }
                continue;
            }
            if (err_out != NULL) {
                *err_out = code;
            }
            return FALSE;
        }
        if (n == 0) {
            if (err_out != NULL) {
                *err_out = WSAECONNRESET;
            }
            return FALSE;
        }
        off += (DWORD)n;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

BOOL ipc_recv_exact(SOCKET s, void *buf, DWORD len, DWORD timeout_ms,
                    DWORD *err_out)
{
    unsigned char *p = (unsigned char *)buf;
    DWORD off = 0;

    while (off < len) {
        int n = recv(s, (char *)(p + off), (int)(len - off),
                     (timeout_ms == INFINITE) ? 0 : 0);

        if (n == SOCKET_ERROR) {
            DWORD code = (DWORD)WSAGetLastError();

            if (code == WSAEWOULDBLOCK) {
                if (!ipc_wait_readable(s, timeout_ms, err_out)) {
                    return FALSE;
                }
                continue;
            }
            if (err_out != NULL) {
                *err_out = code;
            }
            return FALSE;
        }
        if (n == 0) {
            if (err_out != NULL) {
                *err_out = WSAECONNRESET;
            }
            return FALSE;
        }
        off += (DWORD)n;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}
