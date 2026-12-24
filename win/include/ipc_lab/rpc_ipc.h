#ifndef IPC_LAB_RPC_IPC_H
#define IPC_LAB_RPC_IPC_H

#include "ipc_lab/common.h"
#include "ipc_lab_rpc.h" /* MIDL-generated header (build/generated/rpc) */

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* Bind the implicit RPC binding handle to ncalrpc:[endpoint]. */
BOOL ipc_rpc_bind_client(const wchar_t *endpoint, DWORD *err_out);
void ipc_rpc_unbind_client(void);

/* Run the RPC server loop; blocks until RpcMgmtStopServerListening. Returns 0 on success. */
int ipc_rpc_server_run(const wchar_t *endpoint);

/* Ask the listening server (binding handle NULL = all) to stop. */
BOOL ipc_rpc_request_stop(void);

#endif /* IPC_LAB_RPC_IPC_H */
