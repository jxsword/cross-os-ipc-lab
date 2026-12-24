#include "ipc_lab/clipboard_ipc.h"

#include "ipc_lab/error.h"

#include <shellapi.h>

static UINT g_ipc_fmt = 0;

UINT ipc_clipboard_register_format(const wchar_t *name)
{
    if (name == NULL || name[0] == L'\0') {
        return 0;
    }
    return RegisterClipboardFormatW(name);
}

BOOL ipc_clipboard_set(const wchar_t *format_name, const void *data,
                       DWORD len, DWORD *err_out)
{
    HGLOBAL hMem = NULL;
    void *dst = NULL;
    UINT fmt;

    if (data == NULL || len == 0) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    fmt = ipc_clipboard_register_format(format_name);
    if (fmt == 0) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    if (!OpenClipboard(NULL)) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    EmptyClipboard();
    hMem = GlobalAlloc(GMEM_MOVEABLE, len);
    if (hMem == NULL) {
        DWORD code = GetLastError();

        CloseClipboard();
        if (err_out != NULL) {
            *err_out = code;
        }
        return FALSE;
    }
    dst = GlobalLock(hMem);
    if (dst == NULL) {
        DWORD code = GetLastError();

        GlobalFree(hMem);
        CloseClipboard();
        if (err_out != NULL) {
            *err_out = code;
        }
        return FALSE;
    }
    memcpy(dst, data, len);
    GlobalUnlock(hMem);
    if (SetClipboardData(fmt, hMem) == NULL) {
        DWORD code = GetLastError();

        GlobalFree(hMem);
        CloseClipboard();
        if (err_out != NULL) {
            *err_out = code;
        }
        return FALSE;
    }
    CloseClipboard();
    g_ipc_fmt = fmt;
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

BOOL ipc_clipboard_get(UINT format, void *buf, DWORD buf_len, DWORD *len_out,
                       DWORD *err_out)
{
    HGLOBAL hMem = NULL;
    void *src = NULL;
    DWORD size = 0;

    if (buf == NULL || buf_len == 0) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    if (!OpenClipboard(NULL)) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    hMem = GetClipboardData(format);
    if (hMem == NULL) {
        CloseClipboard();
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_DATA;
        }
        return FALSE;
    }
    src = GlobalLock(hMem);
    if (src == NULL) {
        CloseClipboard();
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    size = (DWORD)GlobalSize(hMem);
    if (size > buf_len) {
        size = buf_len;
    }
    memcpy(buf, src, size);
    GlobalUnlock(hMem);
    CloseClipboard();
    if (len_out != NULL) {
        *len_out = size;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

BOOL ipc_clipboard_clear(void)
{
    BOOL ok = FALSE;

    if (OpenClipboard(NULL)) {
        ok = EmptyClipboard();
        CloseClipboard();
    }
    return ok;
}
