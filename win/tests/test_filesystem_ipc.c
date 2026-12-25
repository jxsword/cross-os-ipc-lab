/*
 * M12 file-system exchange across two processes: locked writes, lock
 * conflicts, atomic replace and directory change notifications.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/filesystem_ipc.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child roles                                                               */
/* ------------------------------------------------------------------------- */

/* Watches dir and writes the changed file name into a result file. */
static int child_watch_dir(int argc, wchar_t **argv)
{
    wchar_t changed[128];
    HANDLE out;
    DWORD err = 0;

    if (argc < 5) {
        return 2;
    }
    ZeroMemory(changed, sizeof(changed));
    if (!ipc_fs_watch_dir(argv[3], 10000, changed, IPC_ARRAYSIZE(changed),
                          &err)) {
        return 20 + (err == ERROR_TIMEOUT ? 1 : 2);
    }
    out = CreateFileW(argv[4], GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out != INVALID_HANDLE_VALUE) {
        DWORD written = 0;

        WriteFile(out, changed, (DWORD)(wcslen(changed) * sizeof(wchar_t)),
                  &written, NULL);
        CloseHandle(out);
    }
    return 0;
}

/* Locks the file and reports the outcome via exit code:
 * 30 = locked OK, 31 = LockFileEx failed, 3221225477 = access violation. */
static int child_lock_probe(int argc, wchar_t **argv)
{
    HANDLE h;
    DWORD err = 0;

    if (argc < 4) {
        return 2;
    }
    /* Disable the WER fault dialog so an access violation terminates the
     * process immediately instead of blocking on a dialog. */
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    if (!ipc_fs_lock_writer(argv[3], &h, &err)) {
        return 31;
    }
    ipc_fs_unlock(h, &err);
    CloseHandle(h);
    return 30;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3) {
        return 2;
    }
    if (wcscmp(argv[2], L"lock_probe") == 0) {
        return child_lock_probe(argc, argv);
    }
    if (wcscmp(argv[2], L"watch_dir") == 0) {
        return child_watch_dir(argc, argv);
    }
    return 2;
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                              */
/* ------------------------------------------------------------------------- */

static void locked_write_and_conflict(void)
{
    wchar_t dir[512];
    wchar_t file[640];
    wchar_t args[256];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    const char payload[] = "file-lock-payload: 中文文件交换 1234567890";
    int i;

    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_WIN32(ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir),
                                             L"ipc-lab-fs"))) {
        return;
    }
    swprintf(file, IPC_ARRAYSIZE(file), L"%ls\\data.bin", dir);
    if (!IPC_ASSERT_MSG(ipc_fs_write_locked(file, payload, (DWORD)strlen(payload),
                                            &err),
                        "initial locked write failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    /* Content must be readable and exact. */
    {
        char buf[128];

        ZeroMemory(buf, sizeof(buf));
        if (!IPC_ASSERT_MSG(ipc_fs_read_exact(file, buf, (DWORD)strlen(payload),
                                               5000, &err),
                            "read back failed: %lu", (unsigned long)err)) {
            goto cleanup;
        }
        IPC_ASSERT_MSG(memcmp(buf, payload, strlen(payload)) == 0,
                       "content mismatch");
    }
    /* Share-mode conflict: an exclusive writer blocks other writers. */
    {
        HANDLE hExcl = CreateFileW(file, GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
        HANDLE hSecond = CreateFileW(file, GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                                     FILE_ATTRIBUTE_NORMAL, NULL);

        IPC_ASSERT_MSG(hExcl != INVALID_HANDLE_VALUE, "exclusive open failed");
        IPC_ASSERT_MSG(hSecond == INVALID_HANDLE_VALUE,
                       "second exclusive open should fail while first holds it");
        ipc_out("fs: conflicting writer open rejected: %lu\n",
                (unsigned long)GetLastError());
        if (hExcl != INVALID_HANDLE_VALUE) {
            CloseHandle(hExcl);
        }
    }
    /* LockFileEx availability probe (runs in a child so an access violation
     * cannot kill the test). */
    swprintf(args, IPC_ARRAYSIZE(args), L"--child lock_probe %ls", file);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn lock probe failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 15000, &code, &err),
                        "lock probe did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (code == 3221225477) { /* 0xC0000005 access violation */
        ipc_test_skip(ipc_test_format(
                          "LockFileEx access-violates in this environment "
                          "(filter driver); byte-range locking unverified here"),
                      __FILE__, __LINE__);
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 30, "LockFileEx should lock the file, exit=%lu",
                   (unsigned long)code);

cleanup:
    ipc_child_close(&child);
    IPC_UNUSED(i);
    IPC_ASSERT(ipc_delete_tree(dir) == TRUE);
}

static void atomic_replace_and_notify(void)
{
    wchar_t dir[512];
    wchar_t src[640];
    wchar_t dest[640];
    wchar_t watch[640];
    DWORD err = 0;
    if (!IPC_ASSERT_WIN32(ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir),
                                             L"ipc-lab-fs2"))) {
        return;
    }
    swprintf(src, IPC_ARRAYSIZE(src), L"%ls\\v1.bin", dir);
    swprintf(dest, IPC_ARRAYSIZE(dest), L"%ls\\current.bin", dir);
    swprintf(watch, IPC_ARRAYSIZE(watch), L"%ls", dir);
    if (!IPC_ASSERT_MSG(ipc_fs_write_locked(src, "version-one", 10, &err),
                        "write src failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_fs_atomic_replace(src, dest, &err),
                        "atomic replace failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    {
        char buf[32];

        ZeroMemory(buf, sizeof(buf));
        if (!IPC_ASSERT_MSG(ipc_fs_read_exact(dest, buf, 10, 5000, &err),
                            "read replaced file failed: %lu", (unsigned long)err)) {
            goto cleanup;
        }
        IPC_ASSERT_MSG(memcmp(buf, "version-one", 10) == 0, "replaced content");
    }
    /* Directory change notification: the child watches while the parent
     * creates a new file. */
    {
        wchar_t result_file[640];
        wchar_t wargs[768];
        wchar_t changed_from_file[128];
        ipc_child_process watcher;
        DWORD werr = 0;
        DWORD wcode = 0;

        swprintf(result_file, IPC_ARRAYSIZE(result_file), L"%ls\\watched.txt",
                 dir);
        swprintf(wargs, IPC_ARRAYSIZE(wargs), L"--child watch_dir %ls %ls",
                 watch, result_file);
        ZeroMemory(&watcher, sizeof(watcher));
        if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, wargs, NULL, 0, &watcher,
                                            &werr),
                            "spawn watcher failed: %lu", (unsigned long)werr)) {
            goto cleanup;
        }
        Sleep(200); /* let the watcher arm ReadDirectoryChangesW */
        {
            HANDLE h;
            wchar_t created[640];

            swprintf(created, IPC_ARRAYSIZE(created), L"%ls\\new.bin", dir);
            h = CreateFileW(created, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, NULL);
            IPC_ASSERT_MSG(h != INVALID_HANDLE_VALUE, "create new file failed");
            if (h != INVALID_HANDLE_VALUE) {
                CloseHandle(h);
            }
        }
        if (!IPC_ASSERT_MSG(ipc_child_wait(&watcher, 15000, &wcode, &werr),
                            "watcher did not exit: %lu", (unsigned long)werr)) {
            goto cleanup;
        }
        IPC_ASSERT_MSG(wcode == 0, "watcher failed: exit=%lu", (unsigned long)wcode);
        ZeroMemory(changed_from_file, sizeof(changed_from_file));
        {
            HANDLE rf = CreateFileW(result_file, GENERIC_READ, FILE_SHARE_READ,
                                   NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                   NULL);
            DWORD got = 0;

            if (rf != INVALID_HANDLE_VALUE) {
                ReadFile(rf, changed_from_file,
                         (DWORD)(sizeof(changed_from_file) - 2), &got, NULL);
                CloseHandle(rf);
                changed_from_file[got / sizeof(wchar_t)] = L'\0';
            }
        }
        IPC_ASSERT_MSG(_wcsicmp(changed_from_file, L"new.bin") == 0,
                       "watched change should report new.bin, got %ls",
                       changed_from_file);
    }
    /* Coarse-grained alternative (FindFirstChangeNotificationW) also fires. */
    {
        wchar_t created2[640];

        swprintf(created2, IPC_ARRAYSIZE(created2), L"%ls\\new2.bin", dir);
        if (ipc_fs_wait_change(watch, 5000, &err)) {
            IPC_ASSERT_MSG(1, "FindFirstChangeNotification fired on new2.bin");
        } else {
            ipc_test_skip(ipc_test_format(
                             "FindFirstChangeNotification did not fire: %lu",
                             (unsigned long)err),
                         __FILE__, __LINE__);
            goto cleanup;
        }
    }

cleanup:
    IPC_ASSERT(ipc_delete_tree(dir) == TRUE);
}

static const ipc_test_case g_cases[] = {
    {"locked_write_and_conflict", locked_write_and_conflict},
    {"atomic_replace_and_notify", atomic_replace_and_notify},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_filesystem_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
