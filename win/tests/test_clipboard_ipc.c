/*
 * M09 clipboard with a private format. DEFAULT SKIP (exit 77): this test
 * EMPTIES the user's clipboard and only runs when IPC_LAB_ALLOW_CLIPBOARD=1
 * is set and an interactive desktop is available.
 */
#include "ipc_lab/clipboard_ipc.h"
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/test.h"

static void clipboard_roundtrip(void)
{
    const char payload[] = "IPCLab clipboard payload: 中文 clipboard test 42";
    char buf[128];
    DWORD len = 0;
    DWORD err = 0;
    UINT fmt;
    int i;

    fmt = ipc_clipboard_register_format(L"IPCLabClipTest");
    if (!IPC_ASSERT_MSG(fmt != 0, "RegisterClipboardFormatW failed: %lu",
                        (unsigned long)GetLastError())) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_clipboard_set(L"IPCLabClipTest", payload,
                                          (DWORD)strlen(payload), &err),
                        "SetClipboardData failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    ZeroMemory(buf, sizeof(buf));
    if (!IPC_ASSERT_MSG(ipc_clipboard_get(fmt, buf, sizeof(buf), &len, &err),
                        "GetClipboardData failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(len == strlen(payload), "clipboard length=%lu (expected %lu)",
                   (unsigned long)len, (unsigned long)strlen(payload));
    for (i = 0; i < (int)strlen(payload); i++) {
        if (buf[i] != payload[i]) {
            IPC_ASSERT_MSG(FALSE, "clipboard byte %d mismatch", i);
            goto cleanup;
        }
    }
    ipc_out("clipboard: private format roundtrip OK (%lu bytes)\n",
            (unsigned long)len);

cleanup:
    ipc_clipboard_clear();
}

static const ipc_test_case g_cases[] = {
    {"clipboard_roundtrip", clipboard_roundtrip},
};

int wmain(int argc, wchar_t **argv)
{
    IPC_UNUSED(argc);
    IPC_UNUSED(argv);

    if (!ipc_env_flag(L"IPC_LAB_ALLOW_CLIPBOARD")) {
        ipc_out("[SKIP] clipboard test disabled: set IPC_LAB_ALLOW_CLIPBOARD=1 "
                "to run (WARNING: it empties the current clipboard)\n");
        return 77;
    }
    {
        HWND hwnd = GetConsoleWindow();

        if (hwnd == NULL || !IsWindowVisible(hwnd)) {
            /* No console window is not fatal; require a window station with
             * a visible desktop for the clipboard to be meaningful. */
            HWINSTA ws = GetProcessWindowStation();
            USEROBJECTFLAGS uof;
            DWORD needed = 0;

            if (ws != NULL && GetUserObjectInformationW(ws, UOI_FLAGS, &uof,
                                                       sizeof(uof), &needed) &&
                !(uof.dwFlags & WSF_VISIBLE)) {
                ipc_out("[SKIP] no visible interactive desktop for clipboard\n");
                return 77;
            }
        }
    }
    ipc_test_init("test_clipboard_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
