/*
 * Phase 1 toolchain/API feasibility spike:
 *   - HKCU sandbox registry read/write/delete
 *   - message-only window creation on the current desktop
 *   - Winsock initialization
 *   - ReadDirectoryChangesW overlapped notification
 *   - token elevation query and UAC wrapper linkage (no UAC prompt is shown)
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/elevation.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <winsock2.h>
#include <ws2tcpip.h>

static void test_toolchain_registry_hkcu(void)
{
    wchar_t name[128];
    wchar_t key[320];
    HKEY hkey = NULL;
    DWORD value = 0x5A17u;
    DWORD got = 0;
    DWORD type = 0;
    DWORD cb = sizeof(got);
    const wchar_t text[] = L"中文-registry-探针";
    wchar_t got_text[128];
    DWORD cb_text = sizeof(got_text);
    LONG rc;
    BOOL ok = FALSE;
    BOOL deleted = FALSE;
    HKEY verify = NULL;

    key[0] = L'\0';
    ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"Test");
    swprintf(key, IPC_ARRAYSIZE(key), L"Software\\IPCLab\\%ls", name);

    rc = RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, REG_OPTION_NON_VOLATILE,
                         KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &hkey, NULL);
    if (!IPC_ASSERT_MSG(rc == ERROR_SUCCESS, "RegCreateKeyExW failed: %ld (%ls)",
                        (long)rc, ipc_format_win32((DWORD)rc))) {
        goto cleanup;
    }

    rc = RegSetValueExW(hkey, L"ProbeDword", 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    if (!IPC_ASSERT_MSG(rc == ERROR_SUCCESS, "RegSetValueExW(DWORD) failed: %ld (%ls)",
                        (long)rc, ipc_format_win32((DWORD)rc))) {
        goto cleanup;
    }
    rc = RegSetValueExW(hkey, L"ProbeText", 0, REG_SZ, (const BYTE *)text,
                        (DWORD)((wcslen(text) + 1) * sizeof(wchar_t)));
    if (!IPC_ASSERT_MSG(rc == ERROR_SUCCESS, "RegSetValueExW(REG_SZ) failed: %ld (%ls)",
                        (long)rc, ipc_format_win32((DWORD)rc))) {
        goto cleanup;
    }

    rc = RegQueryValueExW(hkey, L"ProbeDword", NULL, &type, (BYTE *)&got, &cb);
    if (!IPC_ASSERT_MSG(rc == ERROR_SUCCESS, "RegQueryValueExW(DWORD) failed: %ld (%ls)",
                        (long)rc, ipc_format_win32((DWORD)rc))) {
        goto cleanup;
    }
    IPC_ASSERT(type == REG_DWORD);
    IPC_ASSERT(cb == sizeof(got));
    IPC_ASSERT(got == value);

    ZeroMemory(got_text, sizeof(got_text));
    cb_text = sizeof(got_text);
    rc = RegQueryValueExW(hkey, L"ProbeText", NULL, &type, (BYTE *)got_text, &cb_text);
    if (!IPC_ASSERT_MSG(rc == ERROR_SUCCESS, "RegQueryValueExW(REG_SZ) failed: %ld (%ls)",
                        (long)rc, ipc_format_win32((DWORD)rc))) {
        goto cleanup;
    }
    IPC_ASSERT(type == REG_SZ);
    IPC_ASSERT(wcscmp(got_text, text) == 0);

    RegCloseKey(hkey);
    hkey = NULL;
    rc = RegDeleteTreeW(HKEY_CURRENT_USER, key);
    if (!IPC_ASSERT_MSG(rc == ERROR_SUCCESS, "RegDeleteTreeW failed: %ld (%ls)",
                        (long)rc, ipc_format_win32((DWORD)rc))) {
        goto cleanup;
    }
    deleted = TRUE;
    /* Remove the sandbox parent only if it is now empty; failure is harmless. */
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\IPCLab");
    ok = TRUE;

cleanup:
    if (hkey != NULL) {
        RegCloseKey(hkey);
    }
    if (!ok && key[0] != L'\0') {
        RegDeleteTreeW(HKEY_CURRENT_USER, key);
    }
    if (ok) {
        IPC_ASSERT(deleted == TRUE);
        rc = RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &verify);
        IPC_ASSERT(rc == ERROR_FILE_NOT_FOUND);
        if (verify != NULL) {
            RegCloseKey(verify);
        }
    }
}

static void test_toolchain_window_and_desktop(void)
{
    HWINSTA hwinsta = GetProcessWindowStation();
    HDESK hdesk = GetThreadDesktop(GetCurrentThreadId());
    USEROBJECTFLAGS uof;
    DWORD needed = 0;
    BOOL winsta_query = FALSE;
    BOOL desk_query = FALSE;
    BOOL winsta_visible = FALSE;
    BOOL desk_visible = FALSE;
    DWORD session = 0;
    HINSTANCE hinst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    ATOM atom;
    wchar_t cls[64];
    HWND hwnd = NULL;

    IPC_ASSERT(hwinsta != NULL);
    IPC_ASSERT(hdesk != NULL);
    ZeroMemory(&uof, sizeof(uof));
    winsta_query = GetUserObjectInformationW(hwinsta, UOI_FLAGS, &uof, sizeof(uof), &needed);
    if (winsta_query) {
        winsta_visible = (uof.dwFlags & WSF_VISIBLE) ? TRUE : FALSE;
    }
    {
        DWORD winsta_flags = uof.dwFlags;
        ZeroMemory(&uof, sizeof(uof));
        desk_query = GetUserObjectInformationW(hdesk, UOI_FLAGS, &uof, sizeof(uof), &needed);
        if (desk_query) {
            desk_visible = (uof.dwFlags & WSF_VISIBLE) ? TRUE : FALSE;
        }
        IPC_ASSERT(ProcessIdToSessionId(GetCurrentProcessId(), &session) == TRUE);
        ipc_out("toolchain: window station query=%d flags=0x%lx visible=%d; desktop query=%d flags=0x%lx visible=%d; session=%lu remote=%d\n",
                winsta_query ? 1 : 0, (unsigned long)winsta_flags, winsta_visible ? 1 : 0,
                desk_query ? 1 : 0, (unsigned long)uof.dwFlags, desk_visible ? 1 : 0,
                (unsigned long)session, GetSystemMetrics(SM_REMOTESESSION) ? 1 : 0);
    }

    ipc_make_unique_name(cls, IPC_ARRAYSIZE(cls), L"IPCLabSpikeWnd");
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hinst;
    wc.lpszClassName = cls;
    atom = RegisterClassExW(&wc);
    if (!IPC_ASSERT_WIN32(atom != 0)) {
        return;
    }

    hwnd = CreateWindowExW(0, cls, L"IPCLabSpike", 0, 0, 0, 0, 0,
                           HWND_MESSAGE, NULL, hinst, NULL);
    if (hwnd == NULL) {
        DWORD err = GetLastError();
        if (!winsta_visible || !desk_visible) {
            UnregisterClassW(cls, hinst);
            IPC_SKIP_FMT("no visible interactive desktop for message window: %lu", (unsigned long)err);
        }
        IPC_ASSERT_MSG(hwnd != NULL, "CreateWindowExW(HWND_MESSAGE) failed: %lu (%ls)",
                       (unsigned long)err, ipc_format_win32(err));
    } else {
        IPC_ASSERT(IsWindow(hwnd) != FALSE);
        IPC_ASSERT(DestroyWindow(hwnd) != FALSE);
    }
    IPC_ASSERT(UnregisterClassW(cls, hinst) != FALSE);
}

static void test_toolchain_winsock(void)
{
    WSADATA wsa;
    int rc;
    SOCKET s;

    rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (!IPC_ASSERT_MSG(rc == 0, "WSAStartup failed: %d", rc)) {
        return;
    }
    IPC_ASSERT(LOBYTE(wsa.wVersion) == 2);
    IPC_ASSERT(HIBYTE(wsa.wVersion) >= 2);
    ipc_out("toolchain: Winsock version %u.%u\n",
            (unsigned)LOBYTE(wsa.wVersion), (unsigned)HIBYTE(wsa.wVersion));

    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (!IPC_ASSERT_MSG(s != INVALID_SOCKET, "socket(AF_INET, SOCK_STREAM) failed: %d",
                        WSAGetLastError())) {
        WSACleanup();
        return;
    }
    IPC_ASSERT(closesocket(s) == 0);
    IPC_ASSERT(WSACleanup() == 0);
}

static void test_toolchain_read_directory_changes(void)
{
    wchar_t dir[512];
    wchar_t file[640];
    HANDLE hdir = INVALID_HANDLE_VALUE;
    HANDLE hfile = INVALID_HANDLE_VALUE;
    HANDLE hevent = NULL;
    OVERLAPPED ov;
    BOOL ov_pending = FALSE;
    BYTE buf[4096];
    BOOL read_ok;
    DWORD err = 0;
    DWORD wait_rc;
    DWORD bytes = 0;
    BOOL result = FALSE;

    ZeroMemory(&ov, sizeof(ov));
    ZeroMemory(buf, sizeof(buf));
    if (!IPC_ASSERT_WIN32(ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir), L"ipc-lab-spike"))) {
        return;
    }
    swprintf(file, IPC_ARRAYSIZE(file), L"%ls\\spike.txt", dir);

    hdir = CreateFileW(dir, FILE_LIST_DIRECTORY,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING,
                       FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, NULL);
    if (!IPC_ASSERT_WIN32(hdir != INVALID_HANDLE_VALUE)) {
        goto cleanup;
    }
    hevent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!IPC_ASSERT_WIN32(hevent != NULL)) {
        goto cleanup;
    }
    ov.hEvent = hevent;

    SetLastError(0);
    read_ok = ReadDirectoryChangesW(hdir, buf, (DWORD)sizeof(buf), FALSE,
                                    FILE_NOTIFY_CHANGE_FILE_NAME, NULL, &ov, NULL);
    if (!read_ok) {
        err = GetLastError();
        if (!IPC_ASSERT_MSG(err == ERROR_IO_PENDING,
                            "ReadDirectoryChangesW failed: %lu (%ls)",
                            (unsigned long)err, ipc_format_win32(err))) {
            goto cleanup;
        }
        ov_pending = TRUE;
    }

    hfile = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, NULL);
    if (!IPC_ASSERT_WIN32(hfile != INVALID_HANDLE_VALUE)) {
        goto cleanup;
    }
    {
        DWORD written = 0;
        IPC_ASSERT(WriteFile(hfile, "abc", 3, &written, NULL) != FALSE);
        IPC_ASSERT(written == 3);
    }
    CloseHandle(hfile);
    hfile = INVALID_HANDLE_VALUE;

    wait_rc = WaitForSingleObject(hevent, 5000);
    if (!IPC_ASSERT_MSG(wait_rc == WAIT_OBJECT_0,
                        "directory change not delivered: wait=%lu", (unsigned long)wait_rc)) {
        goto cleanup;
    }
    result = GetOverlappedResult(hdir, &ov, &bytes, FALSE);
    if (!IPC_ASSERT_WIN32(result)) {
        goto cleanup;
    }
    ov_pending = FALSE;
    IPC_ASSERT(bytes >= sizeof(FILE_NOTIFY_INFORMATION));
    if (bytes >= sizeof(FILE_NOTIFY_INFORMATION)) {
        const FILE_NOTIFY_INFORMATION *fni = (const FILE_NOTIFY_INFORMATION *)buf;
        wchar_t fname[64];
        DWORD chars = fni->FileNameLength / sizeof(wchar_t);
        if (chars >= IPC_ARRAYSIZE(fname)) {
            chars = IPC_ARRAYSIZE(fname) - 1;
        }
        memcpy(fname, fni->FileName, (size_t)chars * sizeof(wchar_t));
        fname[chars] = L'\0';
        ipc_out("toolchain: directory notification action=%lu file=%ls\n",
                (unsigned long)fni->Action, fname);
        IPC_ASSERT(_wcsicmp(fname, L"spike.txt") == 0);
        IPC_ASSERT(fni->Action == FILE_ACTION_ADDED || fni->Action == FILE_ACTION_MODIFIED);
    }

cleanup:
    if (ov_pending && hdir != INVALID_HANDLE_VALUE) {
        CancelIoEx(hdir, &ov);
        WaitForSingleObject(hevent, 2000);
    }
    if (hfile != INVALID_HANDLE_VALUE) {
        CloseHandle(hfile);
    }
    if (hevent != NULL) {
        CloseHandle(hevent);
    }
    if (hdir != INVALID_HANDLE_VALUE) {
        CloseHandle(hdir);
    }
    IPC_ASSERT(ipc_delete_tree(dir) == TRUE);
}

static void test_toolchain_token_and_uac_surface(void)
{
    ipc_token_info info;
    BOOL elevated;

    IPC_ASSERT(ipc_query_token_info(&info) == TRUE);
    elevated = ipc_is_process_elevated();
    IPC_ASSERT((elevated ? TRUE : FALSE) == info.elevated);
    IPC_ASSERT(info.privilege_count > 0);
    ipc_token_info_print(&info);
    ipc_out("toolchain: ShellExecuteExW(runas) wrapper is compiled and linked; "
            "UAC prompt is not invoked during Phase 1\n");
}

static const ipc_test_case g_cases[] = {
    {"toolchain_registry_hkcu", test_toolchain_registry_hkcu},
    {"toolchain_window_and_desktop", test_toolchain_window_and_desktop},
    {"toolchain_winsock", test_toolchain_winsock},
    {"toolchain_read_directory_changes", test_toolchain_read_directory_changes},
    {"toolchain_token_and_uac_surface", test_toolchain_token_and_uac_surface},
};

int wmain(int argc, wchar_t **argv)
{
    ipc_test_init("test_toolchain_spike", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
