#ifndef IPC_LAB_ANONYMOUS_PIPE_H
#define IPC_LAB_ANONYMOUS_PIPE_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M04 anonymous pipes: one bidirectional channel is two unidirectional pipes. */
BOOL ipc_pipe_create(const SECURITY_ATTRIBUTES *sa, HANDLE *read_end, HANDLE *write_end,
                     DWORD *err_out);

BOOL ipc_write_all(HANDLE h, const void *buf, DWORD len, DWORD *err_out);
BOOL ipc_read_exact(HANDLE h, void *buf, DWORD len, DWORD timeout_ms, DWORD *err_out);

#endif /* IPC_LAB_ANONYMOUS_PIPE_H */
