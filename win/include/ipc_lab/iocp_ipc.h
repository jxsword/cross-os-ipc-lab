#ifndef IPC_LAB_IOCP_IPC_H
#define IPC_LAB_IOCP_IPC_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M11 I/O completion ports used with overlapped named pipes. */

/* Create a new completion port (file == INVALID_HANDLE_VALUE). */
BOOL ipc_iocp_create(HANDLE *out, DWORD *err_out);

/* Associate a handle with the completion port; returns the same port handle. */
HANDLE ipc_iocp_associate(HANDLE port, HANDLE file, ULONG_PTR key, DWORD *err_out);

/* Blocking dequeue with timeout. Returns FALSE on timeout (ERROR_TIMEOUT). */
BOOL ipc_iocp_get(HANDLE port, DWORD timeout_ms, ULONG_PTR *key,
                  DWORD *transferred, OVERLAPPED **ov, DWORD *err_out);

/* Post a custom completion packet (stop sentinel). */
BOOL ipc_iocp_post(HANDLE port, ULONG_PTR key, DWORD transferred, DWORD *err_out);

/* Cancel pending overlapped I/O on a handle. */
BOOL ipc_iocp_cancel(HANDLE file, OVERLAPPED *ov, DWORD *err_out);

#endif /* IPC_LAB_IOCP_IPC_H */
