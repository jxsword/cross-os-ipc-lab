/*
 * M02: handle inheritance with an explicit PROC_THREAD_ATTRIBUTE_HANDLE_LIST
 * and DuplicateHandle (same process and cross-process).
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/handle_passing.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child roles                                                               */
/* ------------------------------------------------------------------------- */

static int child_inherit_check(int argc, wchar_t **argv)
{
    HANDLE hA;
    HANDLE hB;

    if (argc < 5) {
        return 2;
    }
    hA = (HANDLE)(ULONG_PTR)wcstoull(argv[3], NULL, 10);
    hB = (HANDLE)(ULONG_PTR)wcstoull(argv[4], NULL, 10);

    /* A is in the inherited handle list: valid handle, not yet signaled. */
    {
        DWORD wA = WaitForSingleObject(hA, 200);

        if (wA != WAIT_TIMEOUT) {
            return (wA == WAIT_OBJECT_0) ? 21 : 20;
        }
        if (!SetEvent(hA)) {
            return 22;
        }
    }
    /* Try to signal B: succeeds only if B was really inherited. The parent
     * verifies B's state afterwards (an invalid handle or a non-event
     * collision fails SetEvent harmlessly). */
    SetEvent(hB);
    return 0;
}

static int child_dup_target(int argc, wchar_t **argv)
{
    HANDLE hRead;
    HANDLE hEvent;
    ULONG_PTR value = 0;
    BYTE *bytes = (BYTE *)&value;
    DWORD total = 0;
    DWORD w;

    if (argc < 4) {
        return 2;
    }
    hRead = (HANDLE)(ULONG_PTR)wcstoull(argv[3], NULL, 10);
    while (total < (DWORD)sizeof(value)) {
        DWORD got = 0;
        if (!ReadFile(hRead, bytes + total, (DWORD)sizeof(value) - total, &got, NULL)) {
            return 10;
        }
        if (got == 0) {
            return 11;
        }
        total += got;
    }
    hEvent = (HANDLE)value;
    w = WaitForSingleObject(hEvent, 100);
    if (w != WAIT_TIMEOUT) {
        return (w == WAIT_FAILED) ? 20 : 21;
    }
    if (!SetEvent(hEvent)) {
        return 22;
    }
    CloseHandle(hRead);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3) {
        return 2;
    }
    if (wcscmp(argv[2], L"inherit_check") == 0) {
        return child_inherit_check(argc, argv);
    }
    if (wcscmp(argv[2], L"dup_target") == 0) {
        return child_dup_target(argc, argv);
    }
    ipc_out("test_handle_passing: unknown child role %ls\n", argv[2]);
    return 2;
}

/* ------------------------------------------------------------------------- */
/* Parent test cases                                                         */
/* ------------------------------------------------------------------------- */

static void inherit_only_listed_handle(void)
{
    SECURITY_ATTRIBUTES sa;
    HANDLE hA = NULL;
    HANDLE hB = NULL;
    HANDLE inherit[1];
    ipc_child_process child;
    wchar_t args[256];
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;

    ZeroMemory(&child, sizeof(child));
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = (DWORD)sizeof(sa);
    sa.bInheritHandle = TRUE;

    hA = CreateEventW(&sa, TRUE, FALSE, NULL);
    if (!IPC_ASSERT_WIN32(hA != NULL)) {
        goto cleanup;
    }
    /* B starts UNSIGNALED: only a child that really inherited B could
     * signal it (SetEvent on an invalid/foreign handle fails). */
    hB = CreateEventW(&sa, TRUE, FALSE, NULL);
    if (!IPC_ASSERT_WIN32(hB != NULL)) {
        goto cleanup;
    }
    inherit[0] = hA;
    swprintf(args, IPC_ARRAYSIZE(args), L"--child inherit_check %llu %llu",
             (unsigned long long)(ULONG_PTR)hA, (unsigned long long)(ULONG_PTR)hB);

    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, inherit, 1, &child, &err),
                        "spawn inherit_check failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "inherit_check did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(code == 0,
                        "inherit_check failed: exit=%lu (20=bad A wait, 21=A signaled, "
                        "22=SetEvent(A) failed, 23=B inherited, 24=wrong error)",
                        (unsigned long)code)) {
        goto cleanup;
    }
    w = WaitForSingleObject(hA, 0);
    IPC_ASSERT_MSG(w == WAIT_OBJECT_0,
                   "parent A should be signaled by child SetEvent, wait=%lu", (unsigned long)w);
    /* B must remain unsignaled: the child could not inherit it. */
    w = WaitForSingleObject(hB, 0);
    IPC_ASSERT_MSG(w == WAIT_TIMEOUT,
                   "B was signaled by the child: it was inherited despite "
                   "not being in the handle list, wait=%lu", (unsigned long)w);

cleanup:
    if (hA != NULL) {
        CloseHandle(hA);
    }
    if (hB != NULL) {
        CloseHandle(hB);
    }
    ipc_child_close(&child);
}

static void duplicate_handle_same_process(void)
{
    HANDLE h1 = NULL;
    HANDLE h2 = NULL;
    DWORD err = 0;
    DWORD w;

    h1 = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!IPC_ASSERT_WIN32(h1 != NULL)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_duplicate_same_process(h1, 0, FALSE, &h2, &err),
                        "DuplicateHandle(same process) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT(h2 != NULL);
    IPC_ASSERT_MSG(h2 != h1, "duplicated handle should have a different value");
    IPC_ASSERT(SetEvent(h1) != FALSE);
    w = WaitForSingleObject(h2, 0);
    IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "duplicated handle should signal with original, wait=%lu",
                   (unsigned long)w);
    IPC_ASSERT(CloseHandle(h1) != FALSE);
    h1 = NULL;
    w = WaitForSingleObject(h2, 0);
    IPC_ASSERT_MSG(w == WAIT_OBJECT_0,
                   "object must stay alive after closing the original handle, wait=%lu",
                   (unsigned long)w);
    IPC_ASSERT(ResetEvent(h2) != FALSE);
    w = WaitForSingleObject(h2, 0);
    IPC_ASSERT_MSG(w == WAIT_TIMEOUT, "event should be reset through duplicated handle, wait=%lu",
                   (unsigned long)w);

cleanup:
    if (h1 != NULL) {
        CloseHandle(h1);
    }
    if (h2 != NULL) {
        CloseHandle(h2);
    }
}

static void duplicate_handle_cross_process(void)
{
    SECURITY_ATTRIBUTES sa;
    HANDLE hEvent = NULL;
    HANDLE hRead = NULL;
    HANDLE hWrite = NULL;
    HANDLE inherit[1];
    HANDLE hTarget = NULL;
    HANDLE remote = NULL;
    ipc_child_process child;
    wchar_t args[160];
    ULONG_PTR value;
    DWORD written = 0;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;

    ZeroMemory(&child, sizeof(child));
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = (DWORD)sizeof(sa);
    sa.bInheritHandle = TRUE;

    hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!IPC_ASSERT_WIN32(hEvent != NULL)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_WIN32(CreatePipe(&hRead, &hWrite, &sa, 0))) {
        goto cleanup;
    }
    /* Only the read end is inherited by the child. */
    if (!IPC_ASSERT_MSG(ipc_handle_set_inheritable(hWrite, FALSE, &err),
                        "clear inherit on pipe write end failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    inherit[0] = hRead;
    swprintf(args, IPC_ARRAYSIZE(args), L"--child dup_target %llu",
             (unsigned long long)(ULONG_PTR)hRead);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, inherit, 1, &child, &err),
                        "spawn dup_target failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_process_open_for_dup(child.pid, &hTarget, &err),
                        "OpenProcess(PROCESS_DUP_HANDLE) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_duplicate_to_process(hEvent, hTarget, 0, FALSE, &remote, &err),
                        "DuplicateHandle(to child) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    value = (ULONG_PTR)remote;
    if (!IPC_ASSERT_MSG(WriteFile(hWrite, &value, (DWORD)sizeof(value), &written, NULL) &&
                            written == (DWORD)sizeof(value),
                        "writing duplicated handle value to pipe failed: err=%lu",
                        (unsigned long)GetLastError())) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "dup_target did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(code == 0,
                        "dup_target failed: exit=%lu (10/11=pipe read, 20=invalid handle, "
                        "21=unexpected signal state, 22=SetEvent failed)",
                        (unsigned long)code)) {
        goto cleanup;
    }
    w = WaitForSingleObject(hEvent, 0);
    IPC_ASSERT_MSG(w == WAIT_OBJECT_0,
                   "child SetEvent on the duplicated handle should signal parent's event, wait=%lu",
                   (unsigned long)w);

cleanup:
    if (hTarget != NULL) {
        CloseHandle(hTarget);
    }
    if (hWrite != NULL) {
        CloseHandle(hWrite);
    }
    if (hRead != NULL) {
        CloseHandle(hRead);
    }
    if (hEvent != NULL) {
        CloseHandle(hEvent);
    }
    ipc_child_close(&child);
}

static const ipc_test_case g_cases[] = {
    {"inherit_only_listed_handle", inherit_only_listed_handle},
    {"duplicate_handle_same_process", duplicate_handle_same_process},
    {"duplicate_handle_cross_process", duplicate_handle_cross_process},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_handle_passing", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
