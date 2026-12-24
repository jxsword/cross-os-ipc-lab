/*
 * M08 window messages across two processes: the child creates a
 * message-only window and pumps; the parent finds the window by class name
 * and sends WM_COPYDATA with SendMessageTimeout, then stops the child.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/window_messages.h"

static int child_receiver(int argc, wchar_t **argv)
{
    HWND hwnd;
    DWORD err = 0;

    if (argc < 4) {
        return 2;
    }
    hwnd = ipc_wm_create_receiver_window(argv[3], &err);
    if (hwnd == NULL) {
        return 20;
    }
    if (!ipc_wm_pump(hwnd, 30000, &err)) {
        return 21;
    }
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[2], L"receiver") != 0) {
        return 2;
    }
    return child_receiver(argc, argv);
}

static void window_messages_cross_process(void)
{
    wchar_t base[64];
    wchar_t cls[128];
    wchar_t confirm_cls[128];
    wchar_t args[256];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    DWORD confirmed_len = 0;
    HWND hwnd;
    HWND confirm_hwnd;
    const char payload[] = "跨进程 WM_COPYDATA 载荷：中文 + ASCII mixed 1234567890";
    int i;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabWMCls");
    swprintf(cls, IPC_ARRAYSIZE(cls), L"IPCLabWMCls_%ls", base);
    swprintf(confirm_cls, IPC_ARRAYSIZE(confirm_cls), L"IPCLabWMConfirm_%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child receiver %ls", cls);

    /* Parent's own confirm window (receives IPC_WM_CONFIRM from the child). */
    confirm_hwnd = ipc_wm_create_confirm_window(confirm_cls, &err);
    if (!IPC_ASSERT_MSG(confirm_hwnd != NULL,
                        "create confirm window failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn receiver failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    /* Wait for the child's window to appear (window discovery by class). */
    hwnd = NULL;
    for (i = 0; i < 100 && hwnd == NULL; i++) {
        hwnd = ipc_wm_find_window(cls, &err);
        if (hwnd == NULL) {
            Sleep(50);
        }
    }
    if (!IPC_ASSERT_MSG(hwnd != NULL,
                        "window discovery by class %ls failed: %lu (%ls)",
                        cls, (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(IsWindow(hwnd), "discovered window is valid");

    {
        LRESULT reply = ipc_wm_send_copydata(hwnd, confirm_hwnd, payload,
                                             (DWORD)strlen(payload), 5000, &err);

        IPC_ASSERT_MSG(reply != 0,
                       "WM_COPYDATA reply=%lu err=%lu (%ls)",
                       (unsigned long)reply, (unsigned long)err,
                       ipc_format_win32(err));
    }
    IPC_ASSERT_MSG(ipc_wm_pump_confirm(confirm_hwnd, 5000, &confirmed_len,
                                        &err),
                   "no IPC_WM_CONFIRM from receiver: err=%lu (%ls)",
                   (unsigned long)err, ipc_format_win32(err));
    IPC_ASSERT_MSG(confirmed_len == strlen(payload),
                   "receiver confirmed length %lu (expected %lu)",
                   (unsigned long)confirmed_len, (unsigned long)strlen(payload));

    /* Stop the child's pump. */
    IPC_ASSERT(PostMessageW(hwnd, IPC_WM_QUIT_CHILD, 0, 0) != FALSE);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 10000, &code, &err),
                        "receiver did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "receiver failed: exit=%lu (20=create, 21=pump)",
                   (unsigned long)code);

cleanup:
    if (confirm_hwnd != NULL) {
        DestroyWindow(confirm_hwnd);
    }
    ipc_child_close(&child);
}

static const ipc_test_case g_cases[] = {
    {"window_messages_cross_process", window_messages_cross_process},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_window_messages", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
