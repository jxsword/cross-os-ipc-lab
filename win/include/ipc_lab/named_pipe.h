#ifndef IPC_LAB_NAMED_PIPE_H
#define IPC_LAB_NAMED_PIPE_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M04 named pipes. Names are local: \\.\pipe\<unique name>. */
BOOL ipc_named_pipe_server_create(const wchar_t *name, DWORD open_mode, DWORD pipe_mode,
                                  DWORD max_instances, const SECURITY_ATTRIBUTES *sa,
                                  HANDLE *out, DWORD *err_out);

BOOL ipc_named_pipe_client_connect(const wchar_t *name, DWORD desired_access,
                                   DWORD timeout_ms, HANDLE *out, DWORD *err_out);

BOOL ipc_named_pipe_accept(HANDLE server, DWORD timeout_ms, DWORD *err_out);
BOOL ipc_named_pipe_disconnect(HANDLE server, DWORD *err_out);

BOOL ipc_named_pipe_server_write_all(HANDLE server, const void *buf, DWORD len, DWORD *err_out);
BOOL ipc_named_pipe_client_write_all(HANDLE client, const void *buf, DWORD len, DWORD *err_out);
BOOL ipc_named_pipe_server_read_exact(HANDLE server, void *buf, DWORD len,
                                      DWORD timeout_ms, DWORD *err_out);
BOOL ipc_named_pipe_client_read_exact(HANDLE client, void *buf, DWORD len,
                                      DWORD timeout_ms, DWORD *err_out);

BOOL ipc_named_pipe_server_read_message(HANDLE server, void *buf, DWORD buf_len,
                                        DWORD timeout_ms, DWORD *bytes_read, DWORD *err_out);
BOOL ipc_named_pipe_server_write_message(HANDLE server, const void *buf, DWORD len,
                                         DWORD *err_out);

/* Query pipe state (GetNamedPipeHandleStateW): flags include
 * PIPE_READMODE_MESSAGE / PIPE_TYPE_MESSAGE / PIPE_WAIT etc. */
BOOL ipc_named_pipe_query(HANDLE pipe, DWORD *state, DWORD *cur_instances,
                          DWORD *max_instances, DWORD *flags_out, DWORD *client_pid,
                          DWORD *err_out);

/* Impersonation probe: expects ERROR_PRIVILEGE_NOT_HELD without elevation. */
BOOL ipc_named_pipe_impersonate_probe(HANDLE server, DWORD *err_out);

#endif /* IPC_LAB_NAMED_PIPE_H */
