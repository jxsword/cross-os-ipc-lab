/*
 * M10 DDEML minimal conversation across two processes: the child is the
 * server (registers a service name and pumps DDE messages), the parent is
 * the client (DdeConnect + XTYP_REQUEST). Requires an interactive desktop.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/dde_ipc.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

static int child_dde_server(int argc, wchar_t **argv)
{
    DWORD err = 0;
    DWORD i;

    if (argc < 5) {
        return 2;
    }
    if (!ipc_dde_server_init(argv[3], argv[4], L"item", &err)) {
        return 20;
    }
    /* Pump DDE traffic for up to 8 seconds (the client conversation is
     * short; the parent waits up to 15s for us to exit). */
    for (i = 0; i < 80; i++) {
        MSG msg;
        DWORD w = MsgWaitForMultipleObjectsEx(0, NULL, 100, QS_ALLINPUT,
                                              MWMO_INPUTAVAILABLE);

        if (w == WAIT_OBJECT_0) {
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
    ipc_dde_terminate();
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[2], L"dde_server") != 0) {
        return 2;
    }
    return child_dde_server(argc, argv);
}

static void dde_conversation(void)
{
    wchar_t base[64];
    wchar_t service[128];
    wchar_t topic[128];
    wchar_t args[384];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    HDDEDATA hdata;
    DWORD len = 0;
    wchar_t *data = NULL;
    int i;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabDDESvc");
    swprintf(service, IPC_ARRAYSIZE(service), L"IPCLabDDESvc_%ls", base);
    swprintf(topic, IPC_ARRAYSIZE(topic), L"topic_%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child dde_server %ls %ls",
             service, topic);

    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn dde server failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    Sleep(300); /* let the server register its service name */
    hdata = ipc_dde_client_request(service, topic, L"item", &err);
    if (!IPC_ASSERT_MSG(hdata != NULL,
                        "DdeClientTransaction failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    ipc_out("dde: request OK\n");
    data = (wchar_t *)DdeAccessData(hdata, &len);
    if (!IPC_ASSERT_MSG(data != NULL, "DdeAccessData failed: %lu",
                        (unsigned long)GetLastError())) {
        goto cleanup;
    }
    {
        size_t char_len = len / sizeof(wchar_t);

        IPC_ASSERT_MSG(char_len >= 1 && data[char_len - 1] == L'\0',
                       "DDE payload length=%lu", (unsigned long)len);
        ipc_out("dde: payload len=%lu chars=%lu\n",
                (unsigned long)len, (unsigned long)char_len);
        for (i = 0; i < (int)char_len && i < 32; i++) {
            ipc_out("dde:   [%d]=%lc\n", i, data[i]);
        }
        IPC_ASSERT_MSG(char_len == 10 && wcscmp(data, L"中文-DDE-响应") == 0,
                       "DDE payload mismatch: len=%lu", (unsigned long)len);
    }
    DdeUnaccessData(hdata);
    DdeFreeDataHandle(hdata);

    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 15000, &code, &err),
                        "dde server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "dde server failed: exit=%lu", (unsigned long)code);

cleanup:
    ipc_dde_terminate();
    ipc_child_close(&child);
}

static const ipc_test_case g_cases[] = {
    {"dde_conversation", dde_conversation},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_dde_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
