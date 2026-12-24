#include "ipc_lab/rpc_ipc.h"

#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#include <rpc.h>

/* NDR runtime allocation hooks required by the MIDL-generated stubs. */
void *__RPC_USER MIDL_user_allocate(size_t size)
{
    return malloc(size);
}

void __RPC_USER MIDL_user_free(void *p)
{
    free(p);
}

/* Manager routines exported through ipc_lab_rpc.idl (/prefix server srv_). */
extern int srv_RpcAdd(int a, int b);
extern RPC_IF_HANDLE srv_ipc_lab_rpc_v1_0_s_ifspec;

int srv_RpcAdd(int a, int b)
{
    return a + b;
}

/* Client-requested shutdown so tests can stop the server without relying on
 * RpcMgmtStopServerListening from the client process (which only affects a
 * server registered in the calling process). */
void srv_RpcShutdown(void)
{
    RPC_STATUS st = RpcMgmtStopServerListening(NULL);
    if (st != RPC_S_OK) {
        ipc_out("rpc server: RpcMgmtStopServerListening failed: %lu (%ls)\n",
                (unsigned long)st, ipc_format_rpc((unsigned)st));
    }
}

int ipc_rpc_server_run(const wchar_t *endpoint)
{
    RPC_STATUS st;

    if (endpoint == NULL || endpoint[0] == L'\0') {
        ipc_out("rpc server: empty endpoint\n");
        return 1;
    }
    st = RpcServerUseProtseqEpW((RPC_WSTR)L"ncalrpc", RPC_C_PROTSEQ_MAX_REQS_DEFAULT,
                                (RPC_WSTR)endpoint, NULL);
    if (st != RPC_S_OK) {
        ipc_out("rpc server: RpcServerUseProtseqEpW failed: %lu (%ls)\n", (unsigned long)st,
                ipc_format_rpc((unsigned)st));
        return (int)st;
    }
    st = RpcServerRegisterIf(srv_ipc_lab_rpc_v1_0_s_ifspec, NULL, NULL);
    if (st != RPC_S_OK) {
        ipc_out("rpc server: RpcServerRegisterIf failed: %lu (%ls)\n", (unsigned long)st,
                ipc_format_rpc((unsigned)st));
        return (int)st;
    }
    st = RpcServerListen(1, RPC_C_LISTEN_MAX_CALLS_DEFAULT, FALSE);
    if (st != RPC_S_OK) {
        ipc_out("rpc server: RpcServerListen failed: %lu (%ls)\n", (unsigned long)st,
                ipc_format_rpc((unsigned)st));
        RpcServerUnregisterIf(srv_ipc_lab_rpc_v1_0_s_ifspec, NULL, FALSE);
        return (int)st;
    }
    RpcMgmtWaitServerListen();
    RpcServerUnregisterIf(srv_ipc_lab_rpc_v1_0_s_ifspec, NULL, FALSE);
    return 0;
}
