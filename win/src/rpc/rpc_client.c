#include "ipc_lab/rpc_ipc.h"

#include "ipc_lab/error.h"

#include <rpc.h>

BOOL ipc_rpc_bind_client(const wchar_t *endpoint, const wchar_t *protseq,
                        DWORD *err_out)
{
    RPC_WSTR binding = NULL;
    RPC_STATUS st;
    const wchar_t *seq = (protseq != NULL) ? protseq : L"ncalrpc";

    if (endpoint == NULL || endpoint[0] == L'\0') {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    if (ipc_lab_rpc_binding != NULL) {
        RpcBindingFree(&ipc_lab_rpc_binding);
    }
    st = RpcStringBindingComposeW(NULL, (RPC_WSTR)seq, NULL,
                                  (RPC_WSTR)endpoint, NULL, &binding);
    if (st != RPC_S_OK) {
        ipc_out("rpc: RpcStringBindingComposeW(%ls) failed: %lu (%ls)\n", seq,
                (unsigned long)st, ipc_format_rpc((unsigned)st));
        if (err_out != NULL) {
            *err_out = (DWORD)st;
        }
        return FALSE;
    }
    st = RpcBindingFromStringBindingW(binding, &ipc_lab_rpc_binding);
    RpcStringFreeW(&binding);
    if (st != RPC_S_OK) {
        ipc_out("rpc: RpcBindingFromStringBindingW failed: %lu (%ls)\n",
                (unsigned long)st, ipc_format_rpc((unsigned)st));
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

/* --- extended calls (string / array parameters) ------------------------- */

BOOL ipc_rpc_echo_string(const wchar_t *text, wchar_t **out_text, DWORD *err_out)
{
    unsigned long exc = 0;
    unsigned short *out = NULL;

    *out_text = NULL;
    if (ipc_lab_rpc_binding == NULL) {
        *err_out = ERROR_INVALID_STATE;
        return FALSE;
    }
    RpcTryExcept
    {
        RpcEchoString((const unsigned short *)text, &out);
    }
    RpcExcept(1)
    {
        exc = RpcExceptionCode();
    }
    RpcEndExcept
    if (exc != 0) {
        *err_out = (DWORD)exc;
        return FALSE;
    }
    *out_text = (wchar_t *)out;
    *err_out = ERROR_SUCCESS;
    return TRUE;
}

BOOL ipc_rpc_sum_array(const long *values, long count, long *sum_out,
                       DWORD *err_out)
{
    unsigned long exc = 0;

    *sum_out = 0;
    if (ipc_lab_rpc_binding == NULL) {
        *err_out = ERROR_INVALID_STATE;
        return FALSE;
    }
    RpcTryExcept
    {
        RpcSumArray(count, values, sum_out);
    }
    RpcExcept(1)
    {
        exc = RpcExceptionCode();
    }
    RpcEndExcept
    if (exc != 0) {
        *err_out = (DWORD)exc;
        return FALSE;
    }
    *err_out = ERROR_SUCCESS;
    return TRUE;
}

void ipc_rpc_free_string(wchar_t *s)
{
    MIDL_user_free(s);
}
