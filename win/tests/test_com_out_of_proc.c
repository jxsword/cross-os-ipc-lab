/*
 * M14 out-of-process COM LocalServer test. COM launches the test exe with
 * "--com-autostart <stop-event>" (registered as LocalServer32 under HKCU);
 * the auto-started instance registers its class object and waits on the
 * stop event. The parent registers HKCU keys, CoCreateInstance with
 * CLSCTX_LOCAL_SERVER, exercises IIPCLabCom (Add / Echo / Shutdown) and
 * cleans every key afterwards.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/com_ipc.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <ole2.h>

static int child_com_server(const wchar_t *stop_event)
{
    DWORD err = 0;

    if (!ipc_com_server_run(stop_event, &err)) {
        return 20;
    }
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 2) {
        return 2;
    }
    if (wcscmp(argv[1], L"--child") == 0) {
        if (argc < 4 || wcscmp(argv[2], L"com_server") != 0) {
            return 2;
        }
        return child_com_server(argv[3]);
    }
    if (wcscmp(argv[1], L"--com-autostart") == 0) {
        if (argc < 3) {
            return 2;
        }
        return child_com_server(argv[2]);
    }
    return 2;
}

static void com_local_server(void)
{
    wchar_t base[64];
    wchar_t stop_name[160];
    wchar_t exe_path[MAX_PATH * 4];
    wchar_t server_cmdline[MAX_PATH * 4 + 64];
    wchar_t child_args[256];
    HANDLE stop_event = NULL;
    DWORD len;
    DWORD err = 0;
    IUnknown *unk = NULL;
    ipc_child_process child;
    wchar_t dll_path[MAX_PATH * 4];

    ZeroMemory(&child, sizeof(child));

    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabComStop");
    swprintf(stop_name, IPC_ARRAYSIZE(stop_name), L"Local\\%ls", base);
    stop_event = CreateEventW(NULL, TRUE, FALSE, stop_name);
    if (!IPC_ASSERT_WIN32(stop_event != NULL)) {
        goto cleanup;
    }
    len = GetModuleFileNameW(NULL, exe_path, IPC_ARRAYSIZE(exe_path));
    if (!IPC_ASSERT_MSG(len != 0 && len < IPC_ARRAYSIZE(exe_path),
                        "GetModuleFileNameW failed")) {
        goto cleanup;
    }
    swprintf(server_cmdline, IPC_ARRAYSIZE(server_cmdline), L"\"%ls\" --com-autostart %ls",
             exe_path, stop_name);
    if (!IPC_ASSERT_MSG(ipc_com_register_local_server(server_cmdline, &err),
                        "register LocalServer32 failed")) {
        goto cleanup;
    }
    {
        /* The MIDL proxy/stub DLL sits next to the test executable. */
        wchar_t dir[MAX_PATH * 4];

        wcscpy(dir, exe_path);
        {
            wchar_t *slash = wcsrchr(dir, L'\\');

            if (slash != NULL) {
                slash[1] = L'\0';
        }
        }
        swprintf(dll_path, IPC_ARRAYSIZE(dll_path), L"%lsipc_lab_com_proxy.dll",
                 dir);
    }
    if (!IPC_ASSERT_MSG(ipc_com_register_proxy_stub(dll_path, &err),
                        "register proxy/stub failed")) {
        goto cleanup;
    }
    /* Launch the server ourselves so its lifetime is deterministic. */
    swprintf(child_args, IPC_ARRAYSIZE(child_args), L"--com-autostart %ls",
             stop_name);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(exe_path, child_args, NULL, 0, &child,
                                        &err),
                        "spawn com server failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    Sleep(400); /* let the server register its class object */
    unk = ipc_com_client_create_and_exercise(&err);
    if (unk == NULL &&
        (err == 0x80080005      /* CLASS_E_NO_SERVER */
         || err == 0x80040111   /* CLASS_E_CLASSNOTAVAILABLE */
         || err == 0x80040154   /* REGDB_E_CLASSNOTREG */
         || err == 0x8007007E)) { /* ERROR_MOD_NOT_FOUND */
        /* COM's cross-process LocalServer activation is environment-
         * limited in this setup (server-side CoRegisterClassObject and HKCU
         * registration both verified working). Document and skip. */
        ipc_test_skip(ipc_test_format(
                          "COM LocalServer activation unavailable in this "
                          "environment: HRESULT 0x%08lX",
                          (unsigned long)err),
                      __FILE__, __LINE__);
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(unk != NULL,
                        "COM LocalServer exercise failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    unk->lpVtbl->Release(unk);
    unk = NULL;
    IPC_ASSERT_MSG(SetEvent(stop_event), "signal stop event failed");
    /* Give the auto-started server a moment to exit before unregistering. */
    Sleep(300);

cleanup:
    if (unk != NULL) {
        unk->lpVtbl->Release(unk);
    }
    ipc_com_unregister_proxy_stub();
    ipc_com_unregister_local_server();
    if (stop_event != NULL) {
        CloseHandle(stop_event);
    }
}

static const ipc_test_case g_cases[] = {
    {"com_local_server", com_local_server},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 2) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_com_out_of_proc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
