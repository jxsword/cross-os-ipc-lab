#ifndef IPC_LAB_RPC_IPC_H
#define IPC_LAB_RPC_IPC_H

#include "ipc_lab/common.h"
#include "ipc_lab_rpc.h" /* MIDL-generated header (build/generated/rpc) */

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* Bind the implicit RPC binding handle to [protseq]:[endpoint]. */
BOOL ipc_rpc_bind_client(const wchar_t *endpoint, const wchar_t *protseq,
                        DWORD *err_out);
void ipc_rpc_unbind_client(void);

/* Run the RPC server loop on the given protocol sequence (NULL = ncalrpc);
 * blocks until RpcMgmtStopServerListening. Returns 0 on success. */
int ipc_rpc_server_run(const wchar_t *endpoint, const wchar_t *protseq);

/* Ask the listening server (binding handle NULL = all) to stop. */
BOOL ipc_rpc_request_stop(void);

/* Extended calls: string and array parameters. ipc_rpc_echo_string allocates
 * *out_text with MIDL_user_allocate; free with ipc_rpc_free_string. */
BOOL ipc_rpc_echo_string(const wchar_t *text, wchar_t **out_text, DWORD *err_out);
BOOL ipc_rpc_sum_array(const long *values, long count, long *sum_out,
                       DWORD *err_out);
void ipc_rpc_free_string(wchar_t *s);

#endif /* IPC_LAB_RPC_IPC_H */
