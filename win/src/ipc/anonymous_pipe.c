#include "ipc_lab/anonymous_pipe.h"

static void ipc_ap_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_pipe_create(const SECURITY_ATTRIBUTES *sa, HANDLE *read_end, HANDLE *write_end,
                     DWORD *err_out)
{
    HANDLE read = NULL;
    HANDLE write = NULL;

    if (read_end == NULL || write_end == NULL) {
        ipc_ap_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *read_end = NULL;
    *write_end = NULL;
    if (!CreatePipe(&read, &write, (LPSECURITY_ATTRIBUTES)sa, 0)) {
        ipc_ap_err(err_out, GetLastError());
        return FALSE;
    }
    *read_end = read;
    *write_end = write;
    ipc_ap_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_write_all(HANDLE h, const void *buf, DWORD len, DWORD *err_out)
{
    const unsigned char *p = (const unsigned char *)buf;
    DWORD off = 0;

    while (off < len) {
        DWORD written = 0;
        if (!WriteFile(h, p + off, len - off, &written, NULL) || written == 0) {
            ipc_ap_err(err_out, GetLastError());
            return FALSE;
        }
        off += written;
    }
    ipc_ap_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_read_exact(HANDLE h, void *buf, DWORD len, DWORD timeout_ms, DWORD *err_out)
{
    unsigned char *p = (unsigned char *)buf;
    DWORD off = 0;

    while (off < len) {
        DWORD got = 0;
        DWORD w = WaitForSingleObject(h, timeout_ms);

        if (w == WAIT_TIMEOUT) {
            ipc_ap_err(err_out, ERROR_IO_PENDING);
            return FALSE;
        }
        if (w != WAIT_OBJECT_0) {
            ipc_ap_err(err_out, GetLastError());
            return FALSE;
        }
        timeout_ms = INFINITE; /* only the first wait carries the timeout */
        if (!ReadFile(h, p + off, len - off, &got, NULL) || got == 0) {
            ipc_ap_err(err_out, GetLastError());
            return FALSE;
        }
        off += got;
    }
    ipc_ap_err(err_out, ERROR_SUCCESS);
    return TRUE;
}
