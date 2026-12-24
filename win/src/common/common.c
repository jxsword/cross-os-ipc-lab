#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#include <objbase.h>

static SRWLOCK g_ipc_out_lock = SRWLOCK_INIT;
static volatile LONG g_ipc_name_counter = 0;

void ipc_outv(const char *fmt, va_list ap)
{
    char buf[2048];
    int n;
    size_t len;
    HANDLE h;
    DWORD mode;

    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    if (n < 0) {
        return;
    }
    len = ((size_t)n < sizeof(buf)) ? (size_t)n : sizeof(buf) - 1;

    h = GetStdHandle(STD_OUTPUT_HANDLE);
    AcquireSRWLockExclusive(&g_ipc_out_lock);
    if (h != NULL && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode)) {
        wchar_t wbuf[2048];
        int wn = MultiByteToWideChar(CP_UTF8, 0, buf, (int)len, wbuf, (int)IPC_ARRAYSIZE(wbuf));
        if (wn > 0) {
            DWORD written = 0;
            WriteConsoleW(h, wbuf, (DWORD)wn, &written, NULL);
        }
    } else {
        fwrite(buf, 1, len, stdout);
        fflush(stdout);
    }
    ReleaseSRWLockExclusive(&g_ipc_out_lock);
}

void ipc_out(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    ipc_outv(fmt, ap);
    va_end(ap);
}

void ipc_utf16_to_utf8(const wchar_t *src, char *dst, size_t dst_cap)
{
    if (dst == NULL || dst_cap == 0) {
        return;
    }
    dst[0] = '\0';
    if (src == NULL) {
        return;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)dst_cap, NULL, NULL) == 0) {
        dst[0] = '\0';
    }
}

void ipc_utf8_to_utf16(const char *src, wchar_t *dst, size_t dst_cap)
{
    if (dst == NULL || dst_cap == 0) {
        return;
    }
    dst[0] = L'\0';
    if (src == NULL) {
        return;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, (int)dst_cap) == 0) {
        dst[0] = L'\0';
    }
}

void ipc_guid_to_string_w(const GUID *g, wchar_t *buf, size_t cap)
{
    if (buf == NULL || cap == 0) {
        return;
    }
    if (g == NULL) {
        buf[0] = L'\0';
        return;
    }
    swprintf(buf, cap, L"%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
             (unsigned long)g->Data1, (unsigned)g->Data2, (unsigned)g->Data3,
             (unsigned)g->Data4[0], (unsigned)g->Data4[1],
             (unsigned)g->Data4[2], (unsigned)g->Data4[3],
             (unsigned)g->Data4[4], (unsigned)g->Data4[5],
             (unsigned)g->Data4[6], (unsigned)g->Data4[7]);
    buf[cap - 1] = L'\0';
}

void ipc_make_unique_name(wchar_t *buf, size_t cap, const wchar_t *prefix)
{
    LONG seq;
    if (buf == NULL || cap == 0) {
        return;
    }
    seq = InterlockedIncrement(&g_ipc_name_counter);
    swprintf(buf, cap, L"%ls_%lu_%llu_%ld",
             (prefix != NULL) ? prefix : L"IPCLab",
             (unsigned long)GetCurrentProcessId(),
             (unsigned long long)GetTickCount64(),
             (long)seq);
    buf[cap - 1] = L'\0';
}

DWORD ipc_new_guid(GUID *g)
{
    HRESULT hr;
    if (g == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    hr = CoCreateGuid(g);
    if (FAILED(hr)) {
        return (DWORD)hr;
    }
    return ERROR_SUCCESS;
}

BOOL ipc_env_flag(const wchar_t *name)
{
    wchar_t buf[64];
    DWORD n;
    if (name == NULL || name[0] == L'\0') {
        return FALSE;
    }
    n = GetEnvironmentVariableW(name, buf, (DWORD)IPC_ARRAYSIZE(buf));
    if (n == 0 || n >= IPC_ARRAYSIZE(buf)) {
        return FALSE;
    }
    if (_wcsicmp(buf, L"1") == 0 || _wcsicmp(buf, L"true") == 0 || _wcsicmp(buf, L"yes") == 0) {
        return TRUE;
    }
    return FALSE;
}

typedef struct ipc_osversioninfo {
    ULONG dwOSVersionInfoSize;
    ULONG dwMajorVersion;
    ULONG dwMinorVersion;
    ULONG dwBuildNumber;
    ULONG dwPlatformId;
    WCHAR szCSDVersion[128];
} ipc_osversioninfo;

typedef LONG(WINAPI *ipc_rtl_get_version_fn)(ipc_osversioninfo *);

DWORD ipc_get_os_version(DWORD *major, DWORD *minor, DWORD *build)
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    ipc_rtl_get_version_fn fn = NULL;
    ipc_osversioninfo info;

    if (major != NULL) {
        *major = 0;
    }
    if (minor != NULL) {
        *minor = 0;
    }
    if (build != NULL) {
        *build = 0;
    }
    if (ntdll != NULL) {
        fn = (ipc_rtl_get_version_fn)(void *)GetProcAddress(ntdll, "RtlGetVersion");
    }
    if (fn != NULL) {
        ZeroMemory(&info, sizeof(info));
        info.dwOSVersionInfoSize = sizeof(info);
        if (fn(&info) == 0) {
            if (major != NULL) {
                *major = (DWORD)info.dwMajorVersion;
            }
            if (minor != NULL) {
                *minor = (DWORD)info.dwMinorVersion;
            }
            if (build != NULL) {
                *build = (DWORD)info.dwBuildNumber;
            }
            return ERROR_SUCCESS;
        }
    }
    return GetLastError();
}
