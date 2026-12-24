#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#define IPC_ERR_SLOTS 8
#define IPC_ERR_CAP 512

static wchar_t g_ipc_err_bufs[IPC_ERR_SLOTS][IPC_ERR_CAP];
static volatile LONG g_ipc_err_slot = -1;

static wchar_t *ipc_err_next(void)
{
    LONG slot = InterlockedIncrement(&g_ipc_err_slot);
    wchar_t *buf = g_ipc_err_bufs[(ULONG)slot % IPC_ERR_SLOTS];
    buf[0] = L'\0';
    return buf;
}

static void ipc_err_trim(wchar_t *s)
{
    size_t n = wcslen(s);
    while (n > 0) {
        wchar_t c = s[n - 1];
        if (c == L'\r' || c == L'\n' || c == L' ' || c == L'\t') {
            s[--n] = L'\0';
        } else {
            break;
        }
    }
}

static const wchar_t *ipc_err_format_message(HMODULE module, DWORD msg_id, const wchar_t *fallback)
{
    wchar_t *buf = ipc_err_next();
    DWORD flags = FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    const void *source = NULL;
    DWORD n;

    if (module != NULL) {
        flags |= FORMAT_MESSAGE_FROM_HMODULE;
        source = (const void *)module;
    }
    n = FormatMessageW(flags, source, msg_id, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                       buf, IPC_ERR_CAP, NULL);
    if (n == 0) {
        swprintf(buf, IPC_ERR_CAP, L"%ls %lu", fallback, (unsigned long)msg_id);
    } else {
        ipc_err_trim(buf);
    }
    buf[IPC_ERR_CAP - 1] = L'\0';
    return buf;
}

const wchar_t *ipc_format_win32(DWORD err)
{
    return ipc_err_format_message(NULL, err, L"Win32 error");
}

const wchar_t *ipc_format_wsa(int err)
{
    HMODULE ws2 = LoadLibraryExW(L"ws2_32.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
    const wchar_t *res;
    if (ws2 == NULL) {
        return ipc_err_format_message(NULL, (DWORD)err, L"Winsock error");
    }
    res = ipc_err_format_message(ws2, (DWORD)err, L"Winsock error");
    FreeLibrary(ws2);
    return res;
}

const wchar_t *ipc_format_hresult(HRESULT hr)
{
    wchar_t *buf = ipc_err_next();
    DWORD n;

    if (SUCCEEDED(hr)) {
        swprintf(buf, IPC_ERR_CAP, L"HRESULT 0x%08lX (success)", (unsigned long)hr);
        return buf;
    }
    n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL,
                       (DWORD)hr, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                       buf, IPC_ERR_CAP, NULL);
    if (n == 0) {
        swprintf(buf, IPC_ERR_CAP, L"HRESULT 0x%08lX", (unsigned long)hr);
    } else {
        wchar_t tmp[IPC_ERR_CAP];
        ipc_err_trim(buf);
        swprintf(tmp, IPC_ERR_CAP, L"HRESULT 0x%08lX: %ls", (unsigned long)hr, buf);
        wcscpy_s(buf, IPC_ERR_CAP, tmp);
    }
    buf[IPC_ERR_CAP - 1] = L'\0';
    return buf;
}

const wchar_t *ipc_format_rpc(unsigned err)
{
    HMODULE rpcrt = LoadLibraryExW(L"rpcrt4.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
    const wchar_t *res;
    if (rpcrt == NULL) {
        return ipc_err_format_message(NULL, (DWORD)err, L"RPC error");
    }
    res = ipc_err_format_message(rpcrt, (DWORD)err, L"RPC error");
    FreeLibrary(rpcrt);
    return res;
}

const wchar_t *ipc_format_last_error(void)
{
    return ipc_format_win32(GetLastError());
}
