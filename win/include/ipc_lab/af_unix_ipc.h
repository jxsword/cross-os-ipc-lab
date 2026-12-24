#ifndef IPC_LAB_AF_UNIX_IPC_H
#define IPC_LAB_AF_UNIX_IPC_H

/* winsock2.h must precede windows.h (pulled in by common.h). */
#include <winsock2.h>
#include <afunix.h>

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M07 AF_UNIX path-name sockets (Windows 10 17063+). */
SOCKET ipc_afunix_stream(SOCKET *out, DWORD *err_out);
BOOL ipc_afunix_bind_listen(const char *path, SOCKET s, DWORD *err_out);
SOCKET ipc_afunix_accept(SOCKET s, DWORD timeout_ms, DWORD *err_out);
SOCKET ipc_afunix_connect(const char *path, DWORD timeout_ms, DWORD *err_out);

#endif /* IPC_LAB_AF_UNIX_IPC_H */
