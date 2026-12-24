#include "ipc_lab/rpc_ipc.h"

#include "ipc_lab/error.h"

#include <rpc.h>

BOOL ipc_rpc_bind_client(const wchar_t *endpoint, DWORD *err_out)
{
    RPC_WSTR binding = NULL;
    RPC_STATUS st;

    if (endpoint == NULL || endpoint[0] == L'\0') {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    if (ipc_lab_rpc_binding != NULL) {
        RpcBindingFree(&ipc_lab_rpc_binding);
    }
    st = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL,
                                  (RPC_WSTR)endpoint, NULL, &binding);
    if (st != RPC_S_OK) {
        ipc_out("rpc: RpcStringBindingComposeW failed: %lu (%ls)\n", (unsigned long)st,
                ipc_format_rpc((unsigned)st));
        if (err_out != NULL) {
            *err_out = (DWORD)st;
        }
        return FALSE;
    }
    st = RpcBindingFromStringBindingW(binding, &ipc_lab_rpc_binding);
    RpcStringFreeW(&binding);
    if (st != RPC_S_OK) {
        ipc_out("rpc: RpcBindingFromStringBindingW failed: %lu (%ls)\n", (unsigned long)st,
                ipc_format_rpc((unsigned)st));
        if (err_out != NULL) {
            *err_out = (DWORD)st;
        }
        return FALSE;
    }
    return TRUE;
}

void ipc_rpc_unbind_client(void)
{
    if (ipc_lab_rpc_binding != NULL) {
        RpcBindingFree(&ipc_lab_rpc_binding);
    }
}

BOOL ipc_rpc_request_stop(void)
{
    unsigned long exc = 0;

    if (ipc_lab_rpc_binding == NULL) {
        ipc_out("rpc: request_stop called without an active binding\n");
        return FALSE;
    }
    RpcTryExcept
    {
        RpcShutdown();
    }
    RpcExcept(1)
    {
        exc = RpcExceptionCode();
    }
    RpcEndExcept
    if (exc != 0) {
        ipc_out("rpc: RpcShutdown raised exception %lu (%ls)\n",
                exc, ipc_format_rpc((unsigned)exc));
        return FALSE;
    }
    return TRUE;
}
