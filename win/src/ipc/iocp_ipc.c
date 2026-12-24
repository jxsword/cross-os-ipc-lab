#include "ipc_lab/iocp_ipc.h"

static void ipc_iocp_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_iocp_create(HANDLE *out, DWORD *err_out)
{
    HANDLE port;

    if (out == NULL) {
        ipc_iocp_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 0);
    if (port == NULL) {
        ipc_iocp_err(err_out, GetLastError());
        return FALSE;
    }
    *out = port;
    ipc_iocp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

HANDLE ipc_iocp_associate(HANDLE port, HANDLE file, ULONG_PTR key, DWORD *err_out)
{
    HANDLE associated;

    if (port == NULL || file == NULL) {
        ipc_iocp_err(err_out, ERROR_INVALID_PARAMETER);
        return NULL;
    }
    associated = CreateIoCompletionPort(file, port, key, 0);
    if (associated == NULL) {
        ipc_iocp_err(err_out, GetLastError());
        return NULL;
    }
    ipc_iocp_err(err_out, ERROR_SUCCESS);
    return associated;
}

BOOL ipc_iocp_get(HANDLE port, DWORD timeout_ms, ULONG_PTR *key,
                  DWORD *transferred, OVERLAPPED **ov, DWORD *err_out)
{
    ULONG_PTR k = 0;
    DWORD bytes = 0;
    OVERLAPPED *o = NULL;
    DWORD w;

    if (port == NULL) {
        ipc_iocp_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    w = WaitForSingleObject(port, timeout_ms);
    if (w == WAIT_TIMEOUT) {
        ipc_iocp_err(err_out, ERROR_TIMEOUT);
        return FALSE;
    }
    if (w != WAIT_OBJECT_0) {
        ipc_iocp_err(err_out, GetLastError());
        return FALSE;
    }
    if (!GetQueuedCompletionStatus(port, &bytes, &k, &o, 0)) {
        ipc_iocp_err(err_out, GetLastError());
        return FALSE;
    }
    if (key != NULL) {
        *key = k;
    }
    if (transferred != NULL) {
        *transferred = bytes;
    }
    if (ov != NULL) {
        *ov = o;
    }
    ipc_iocp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_iocp_post(HANDLE port, ULONG_PTR key, DWORD transferred, DWORD *err_out)
{
    if (!PostQueuedCompletionStatus(port, transferred, key, NULL)) {
        ipc_iocp_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_iocp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_iocp_cancel(HANDLE file, OVERLAPPED *ov, DWORD *err_out)
{
    if (!CancelIoEx(file, ov)) {
        ipc_iocp_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_iocp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}
