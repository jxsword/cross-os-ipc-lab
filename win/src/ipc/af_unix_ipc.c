#include "ipc_lab/af_unix_ipc.h"

#include "ipc_lab/error.h"

SOCKET ipc_afunix_stream(SOCKET *out, DWORD *err_out)
{
    SOCKET s;

    if (out == NULL) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return INVALID_SOCKET;
    }
    *out = INVALID_SOCKET;
    s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return INVALID_SOCKET;
    }
    *out = s;
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return s;
}

BOOL ipc_afunix_bind_listen(const char *path, SOCKET s, DWORD *err_out)
{
    struct sockaddr_un addr;

    if (path == NULL || path[0] == '\0' || s == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    ZeroMemory(&addr, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy_s(addr.sun_path, sizeof(addr.sun_path), path, _TRUNCATE);
    if (bind(s, (struct sockaddr *)&addr, (int)sizeof(addr)) == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return FALSE;
    }
    if (listen(s, SOMAXCONN) == SOCKET_ERROR) {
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

SOCKET ipc_afunix_accept(SOCKET s, DWORD timeout_ms, DWORD *err_out)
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
        return INVALID_SOCKET;
    }
    if (rc == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return INVALID_SOCKET;
    }
    SetLastError(0);
    {
        int len = sizeof(struct sockaddr_un);
        SOCKET out = accept(s, NULL, &len);

        if (out == INVALID_SOCKET) {
            if (err_out != NULL) {
                *err_out = (DWORD)WSAGetLastError();
            }
            return INVALID_SOCKET;
        }
        if (err_out != NULL) {
            *err_out = ERROR_SUCCESS;
        }
        return out;
    }
}

SOCKET ipc_afunix_connect(const char *path, DWORD timeout_ms, DWORD *err_out)
{
    SOCKET s;
    struct sockaddr_un addr;
    fd_set wfds;
    struct timeval tv;
    int rc;
    int opt_len = sizeof(int);
    int opt_val = 0;

    if (path == NULL || path[0] == '\0') {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return INVALID_SOCKET;
    }
    s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return INVALID_SOCKET;
    }
    ZeroMemory(&addr, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy_s(addr.sun_path, sizeof(addr.sun_path), path, _TRUNCATE);
    if (connect(s, (struct sockaddr *)&addr, (int)sizeof(addr)) == SOCKET_ERROR) {
        DWORD code = (DWORD)WSAGetLastError();

        if (code == WSAEWOULDBLOCK) {
            /* Non-blocking connect: wait for writability + SO_ERROR check. */
            FD_ZERO(&wfds);
            FD_SET(s, &wfds);
            tv.tv_sec = (long)(timeout_ms / 1000);
            tv.tv_usec = (long)((timeout_ms % 1000) * 1000);
            rc = select((int)s + 1, NULL, &wfds, NULL, &tv);
            if (rc == 0) {
                closesocket(s);
                if (err_out != NULL) {
                    *err_out = WSAETIMEDOUT;
                }
                return INVALID_SOCKET;
        }
            if (rc == SOCKET_ERROR) {
                closesocket(s);
                if (err_out != NULL) {
                    *err_out = (DWORD)WSAGetLastError();
                }
                return INVALID_SOCKET;
            }
            if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&opt_val, &opt_len) ==
                SOCKET_ERROR) {
                closesocket(s);
                if (err_out != NULL) {
                    *err_out = (DWORD)WSAGetLastError();
                }
                return INVALID_SOCKET;
            }
            if (opt_val != 0) {
                closesocket(s);
                if (err_out != NULL) {
                    *err_out = (DWORD)opt_val;
                }
                return INVALID_SOCKET;
            }
        } else {
            closesocket(s);
            if (err_out != NULL) {
                *err_out = code;
            }
            return INVALID_SOCKET;
        }
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return s;
}
