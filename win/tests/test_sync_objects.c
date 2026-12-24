/*
 * M01: named synchronization objects across two processes.
 * The same executable is spawned with "--child <role> <args...>" for the
 * waiter / holder side; every blocking wait has a finite timeout.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/sync_objects.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child roles                                                               */
/* ------------------------------------------------------------------------- */

static int child_event_waiter(int argc, wchar_t **argv)
{
    HANDLE h;
    DWORD err = 0;
    DWORD timeout_ms = 5000;
    DWORD w;

    if (argc < 4) {
        return 2;
    }
    if (argc >= 5) {
        timeout_ms = (DWORD)wcstoul(argv[4], NULL, 10);
    }
    h = ipc_event_open(argv[3], &err);
    if (h == NULL) {
        return 10;
    }
    w = ipc_wait(h, timeout_ms, &err);
    CloseHandle(h);
    if (w == WAIT_OBJECT_0) {
        return 0;
    }
    return (w == WAIT_TIMEOUT) ? 11 : 12;
}

static int child_mutex_waiter(int argc, wchar_t **argv)
{
    HANDLE h;
    DWORD err = 0;
    DWORD wait_ms = 5000;
    DWORD hold_ms = 50;
    DWORD w;

    if (argc < 4) {
        return 2;
    }
    if (argc >= 5) {
        wait_ms = (DWORD)wcstoul(argv[4], NULL, 10);
    }
    if (argc >= 6) {
        hold_ms = (DWORD)wcstoul(argv[5], NULL, 10);
    }
    h = ipc_mutex_open(argv[3], &err);
    if (h == NULL) {
        return 10;
    }
    w = ipc_wait(h, wait_ms, &err);
    if (w == WAIT_OBJECT_0 || w == WAIT_ABANDONED) {
        Sleep(hold_ms);
        if (!ipc_mutex_release(h, &err)) {
            CloseHandle(h);
            return 12;
        }
        CloseHandle(h);
        return 0;
    }
    CloseHandle(h);
    return (w == WAIT_TIMEOUT) ? 11 : 13;
}

static int child_mutex_abandoner(int argc, wchar_t **argv)
{
    HANDLE hMutex;
    HANDLE hReady;
    DWORD err = 0;
    DWORD w;

    if (argc < 5) {
        return 2;
    }
    hMutex = ipc_mutex_open(argv[3], &err);
    if (hMutex == NULL) {
        return 10;
    }
    w = ipc_wait(hMutex, 5000, &err);
    if (w != WAIT_OBJECT_0 && w != WAIT_ABANDONED) {
        CloseHandle(hMutex);
        return 11;
    }
    hReady = ipc_event_open(argv[4], &err);
    if (hReady == NULL) {
        ipc_mutex_release(hMutex, &err);
        CloseHandle(hMutex);
        return 12;
    }
    if (!ipc_event_signal(hReady, &err)) {
        CloseHandle(hReady);
        ipc_mutex_release(hMutex, &err);
        CloseHandle(hMutex);
        return 13;
    }
    CloseHandle(hReady);
    /* Hold the mutex until the parent terminates this process. */
    Sleep(60000);
    ipc_mutex_release(hMutex, &err);
    CloseHandle(hMutex);
    return 14;
}

static int child_semaphore_consumer(int argc, wchar_t **argv)
{
    HANDLE h;
    DWORD err = 0;
    long count;
    long i;

    if (argc < 5) {
        return 2;
    }
    count = wcstol(argv[4], NULL, 10);
    if (count < 0) {
        return 2;
    }
    h = ipc_semaphore_open(argv[3], &err);
    if (h == NULL) {
        return 10;
    }
    for (i = 0; i < count; i++) {
        DWORD w = ipc_wait(h, 5000, &err);
        if (w != WAIT_OBJECT_0) {
            CloseHandle(h);
            return 11;
        }
    }
    CloseHandle(h);
    return 0;
}

static int child_timer_waiter(int argc, wchar_t **argv)
{
    HANDLE h;
    DWORD err = 0;
    DWORD timeout_ms = 5000;
    DWORD w;

    if (argc < 4) {
        return 2;
    }
    if (argc >= 5) {
        timeout_ms = (DWORD)wcstoul(argv[4], NULL, 10);
    }
    h = ipc_timer_open(argv[3], &err);
    if (h == NULL) {
        return 10;
    }
    w = ipc_wait(h, timeout_ms, &err);
    CloseHandle(h);
    if (w == WAIT_OBJECT_0) {
        return 0;
    }
    return (w == WAIT_TIMEOUT) ? 11 : 12;
}

static int child_exit_code(int argc, wchar_t **argv)
{
    DWORD sleep_ms;
    int code;

    if (argc < 5) {
        return 2;
    }
    sleep_ms = (DWORD)wcstoul(argv[3], NULL, 10);
    code = (int)wcstol(argv[4], NULL, 10);
    Sleep(sleep_ms);
    return code;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3) {
        return 2;
    }
    if (wcscmp(argv[2], L"event_waiter") == 0) {
        return child_event_waiter(argc, argv);
    }
    if (wcscmp(argv[2], L"mutex_waiter") == 0) {
        return child_mutex_waiter(argc, argv);
    }
    if (wcscmp(argv[2], L"mutex_abandoner") == 0) {
        return child_mutex_abandoner(argc, argv);
    }
    if (wcscmp(argv[2], L"semaphore_consumer") == 0) {
        return child_semaphore_consumer(argc, argv);
    }
    if (wcscmp(argv[2], L"timer_waiter") == 0) {
        return child_timer_waiter(argc, argv);
    }
    if (wcscmp(argv[2], L"exit_code") == 0) {
        return child_exit_code(argc, argv);
    }
    ipc_out("test_sync_objects: unknown child role %ls\n", argv[2]);
    return 2;
}

/* ------------------------------------------------------------------------- */
/* Parent test cases                                                         */
/* ------------------------------------------------------------------------- */

static void auto_reset_event_cross_process(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t args[320];
    HANDLE hEvent = NULL;
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabEvtAuto");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child event_waiter %ls 5000", name);

    hEvent = ipc_event_create(name, FALSE, FALSE, &err);
    if (!IPC_ASSERT_MSG(hEvent != NULL, "CreateEventExW(auto) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    w = ipc_wait(hEvent, 0, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_TIMEOUT, "auto-reset event starts signaled? wait=%lu",
                        (unsigned long)w)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn event_waiter failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_event_signal(hEvent, &err), "SetEvent failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "event_waiter did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(code == 0, "event_waiter failed: exit=%lu", (unsigned long)code)) {
        goto cleanup;
    }
    /* The child consumed the auto-reset signal, so the event is reset again. */
    w = ipc_wait(hEvent, 0, &err);
    IPC_ASSERT_MSG(w == WAIT_TIMEOUT,
                   "auto-reset event should be reset after child consumed it, wait=%lu",
                   (unsigned long)w);

    /* A second signal wakes the parent and is consumed (auto-reset). */
    IPC_ASSERT(ipc_event_signal(hEvent, &err) == TRUE);
    w = ipc_wait(hEvent, 0, &err);
    IPC_ASSERT(w == WAIT_OBJECT_0);
    w = ipc_wait(hEvent, 0, &err);
    IPC_ASSERT(w == WAIT_TIMEOUT);

cleanup:
    if (hEvent != NULL) {
        CloseHandle(hEvent);
    }
    ipc_child_close(&child);
}

static void manual_reset_event_cross_process(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t args[320];
    HANDLE hEvent = NULL;
    ipc_child_process child1;
    ipc_child_process child2;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;

    ZeroMemory(&child1, sizeof(child1));
    ZeroMemory(&child2, sizeof(child2));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabEvtManual");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child event_waiter %ls 5000", name);

    hEvent = ipc_event_create(name, TRUE, FALSE, &err);
    if (!IPC_ASSERT_MSG(hEvent != NULL, "CreateEventExW(manual) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child1, &err),
                        "spawn waiter1 failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child2, &err),
                        "spawn waiter2 failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_event_signal(hEvent, &err), "SetEvent failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child1, 5000, &code, &err),
                        "waiter1 did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "waiter1 failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child2, 5000, &code, &err),
                        "waiter2 did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "waiter2 failed: exit=%lu", (unsigned long)code);

    w = ipc_wait(hEvent, 0, &err);
    IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "manual-reset event should stay signaled, wait=%lu",
                   (unsigned long)w);
    IPC_ASSERT(ipc_event_reset(hEvent, &err) == TRUE);
    w = ipc_wait(hEvent, 0, &err);
    IPC_ASSERT(w == WAIT_TIMEOUT);

cleanup:
    if (hEvent != NULL) {
        CloseHandle(hEvent);
    }
    ipc_child_close(&child1);
    ipc_child_close(&child2);
}

static void mutex_cross_process_contention(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t args[320];
    HANDLE hMutex = NULL;
    ipc_child_process child;
    BOOL owned = FALSE;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabMtx");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child mutex_waiter %ls 5000 50", name);

    hMutex = ipc_mutex_create(name, TRUE, &err);
    if (!IPC_ASSERT_MSG(hMutex != NULL, "CreateMutexExW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    owned = TRUE;

    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn mutex_waiter failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    Sleep(300);
    w = WaitForSingleObject(child.process, 0);
    if (!IPC_ASSERT_MSG(w == WAIT_TIMEOUT,
                        "mutex waiter should stay blocked while parent owns mutex, wait=%lu",
                        (unsigned long)w)) {
        goto cleanup;
    }

    if (!IPC_ASSERT_MSG(ipc_mutex_release(hMutex, &err), "ReleaseMutex failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        owned = FALSE;
        goto cleanup;
    }
    owned = FALSE;

    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "mutex_waiter did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(code == 0, "mutex_waiter failed: exit=%lu", (unsigned long)code)) {
        goto cleanup;
    }

    /* The child released the mutex before exiting, so the parent can take it. */
    w = ipc_wait(hMutex, 0, &err);
    if (IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "mutex not free after child release, wait=%lu",
                       (unsigned long)w)) {
        owned = TRUE;
        if (!IPC_ASSERT_MSG(ipc_mutex_release(hMutex, &err), "ReleaseMutex failed: %lu (%ls)",
                            (unsigned long)err, ipc_format_win32(err))) {
            owned = FALSE;
            goto cleanup;
        }
        owned = FALSE;
    }

cleanup:
    if (owned && hMutex != NULL) {
        ipc_mutex_release(hMutex, NULL);
    }
    if (hMutex != NULL) {
        CloseHandle(hMutex);
    }
    ipc_child_close(&child);
}

static void mutex_abandoned_after_owner_terminated(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t ready_base[64];
    wchar_t ready_name[160];
    wchar_t args[400];
    HANDLE hMutex = NULL;
    HANDLE hReady = NULL;
    ipc_child_process child;
    BOOL owned = FALSE;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabMtxAbandon");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    ipc_make_unique_name(ready_base, IPC_ARRAYSIZE(ready_base), L"IPCLabMtxReady");
    swprintf(ready_name, IPC_ARRAYSIZE(ready_name), L"Local\\%ls", ready_base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child mutex_abandoner %ls %ls", name, ready_name);

    hMutex = ipc_mutex_create(name, FALSE, &err);
    if (!IPC_ASSERT_MSG(hMutex != NULL, "CreateMutexExW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    hReady = ipc_event_create(ready_name, TRUE, FALSE, &err);
    if (!IPC_ASSERT_MSG(hReady != NULL, "CreateEventExW(ready) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn mutex_abandoner failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    w = ipc_wait(hReady, 5000, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "abandoner did not become owner: wait=%lu err=%lu (%ls)",
                        (unsigned long)w, (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    w = ipc_wait(hMutex, 0, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_TIMEOUT, "mutex should be owned by child, wait=%lu",
                        (unsigned long)w)) {
        goto cleanup;
    }

    /* Kill the owner while it holds the mutex: the next waiter must see WAIT_ABANDONED. */
    ipc_child_terminate(&child);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "terminated child did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    w = ipc_wait(hMutex, 5000, &err);
    if (w == WAIT_ABANDONED || w == WAIT_OBJECT_0) {
        IPC_ASSERT_MSG(w == WAIT_ABANDONED,
                       "expected WAIT_ABANDONED (0x80) after owner termination, got %lu",
                       (unsigned long)w);
        owned = TRUE;
        if (!IPC_ASSERT_MSG(ipc_mutex_release(hMutex, &err), "ReleaseMutex failed: %lu (%ls)",
                            (unsigned long)err, ipc_format_win32(err))) {
            owned = FALSE;
            goto cleanup;
        }
        owned = FALSE;
        w = ipc_wait(hMutex, 0, &err);
        if (IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "mutex not reusable after abandon, wait=%lu",
                           (unsigned long)w)) {
            owned = TRUE;
            if (!IPC_ASSERT_MSG(ipc_mutex_release(hMutex, &err), "ReleaseMutex failed: %lu (%ls)",
                                (unsigned long)err, ipc_format_win32(err))) {
                owned = FALSE;
                goto cleanup;
            }
            owned = FALSE;
        }
    } else {
        IPC_ASSERT_MSG(FALSE, "expected WAIT_ABANDONED after owner termination, wait=%lu err=%lu",
                       (unsigned long)w, (unsigned long)err);
    }

cleanup:
    if (owned && hMutex != NULL) {
        ipc_mutex_release(hMutex, NULL);
    }
    if (hMutex != NULL) {
        CloseHandle(hMutex);
    }
    if (hReady != NULL) {
        CloseHandle(hReady);
    }
    ipc_child_close(&child);
}

static void semaphore_cross_process_and_limits(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t args[320];
    HANDLE hSem = NULL;
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;
    LONG prev = -1;
    BOOL ok;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabSem");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child semaphore_consumer %ls 3", name);

    hSem = ipc_semaphore_create(name, 0, 3, &err);
    if (!IPC_ASSERT_MSG(hSem != NULL, "CreateSemaphoreExW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    ok = ipc_semaphore_release(hSem, 4, NULL, &err);
    if (!IPC_ASSERT_MSG(ok == FALSE && err == ERROR_TOO_MANY_POSTS,
                        "ReleaseSemaphore over max: ok=%d err=%lu (expected ERROR_TOO_MANY_POSTS=298)",
                        ok ? 1 : 0, (unsigned long)err)) {
        goto cleanup;
    }
    w = ipc_wait(hSem, 50, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_TIMEOUT, "empty semaphore wait should time out, wait=%lu",
                        (unsigned long)w)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn semaphore_consumer failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    Sleep(200);
    w = WaitForSingleObject(child.process, 0);
    if (!IPC_ASSERT_MSG(w == WAIT_TIMEOUT, "consumer should be waiting for semaphore, wait=%lu",
                        (unsigned long)w)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_semaphore_release(hSem, 3, &prev, &err),
                        "ReleaseSemaphore(3) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(prev == 0, "previous semaphore count should be 0, got %ld", (long)prev);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "semaphore_consumer did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(code == 0, "semaphore_consumer failed: exit=%lu", (unsigned long)code)) {
        goto cleanup;
    }
    w = ipc_wait(hSem, 0, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_TIMEOUT, "semaphore should be exhausted, wait=%lu",
                        (unsigned long)w)) {
        goto cleanup;
    }
    prev = -1;
    if (!IPC_ASSERT_MSG(ipc_semaphore_release(hSem, 1, &prev, &err),
                        "ReleaseSemaphore(1) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT(prev == 0);
    w = ipc_wait(hSem, 0, &err);
    IPC_ASSERT(w == WAIT_OBJECT_0);
    w = ipc_wait(hSem, 0, &err);
    IPC_ASSERT(w == WAIT_TIMEOUT);

cleanup:
    if (hSem != NULL) {
        CloseHandle(hSem);
    }
    ipc_child_close(&child);
}

static void waitable_timer_relative_cross_process(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t args[320];
    HANDLE hTimer = NULL;
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    ULONGLONG start;
    ULONGLONG elapsed;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabTimerRel");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child timer_waiter %ls 5000", name);

    hTimer = ipc_timer_create(name, &err);
    if (!IPC_ASSERT_MSG(hTimer != NULL, "CreateWaitableTimerExW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn timer_waiter failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    Sleep(100);
    start = GetTickCount64();
    if (!IPC_ASSERT_MSG(ipc_timer_set_relative(hTimer, 300, &err),
                        "SetWaitableTimer(relative 300ms) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "timer_waiter did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    elapsed = GetTickCount64() - start;
    ipc_out("timer relative 300ms: child exit=%lu elapsed=%llu ms\n",
            (unsigned long)code, (unsigned long long)elapsed);
    IPC_ASSERT_MSG(code == 0, "timer_waiter failed: exit=%lu", (unsigned long)code);
    IPC_ASSERT_MSG(elapsed >= 200, "relative timer fired too early: %llu ms",
                   (unsigned long long)elapsed);
    IPC_ASSERT_MSG(elapsed < 5000, "relative timer took too long: %llu ms",
                   (unsigned long long)elapsed);

cleanup:
    if (hTimer != NULL) {
        CloseHandle(hTimer);
    }
    ipc_child_close(&child);
}

static void waitable_timer_absolute_cross_process(void)
{
    wchar_t base[64];
    wchar_t name[160];
    wchar_t args[320];
    HANDLE hTimer = NULL;
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    ULONGLONG start;
    ULONGLONG elapsed;
    FILETIME ft;
    ULARGE_INTEGER due;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabTimerAbs");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child timer_waiter %ls 5000", name);

    hTimer = ipc_timer_create(name, &err);
    if (!IPC_ASSERT_MSG(hTimer != NULL, "CreateWaitableTimerExW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn timer_waiter failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    Sleep(100);
    GetSystemTimeAsFileTime(&ft);
    due.LowPart = ft.dwLowDateTime;
    due.HighPart = ft.dwHighDateTime;
    due.QuadPart += 400ULL * 10000ULL; /* 400 ms after now (UTC FILETIME) */
    start = GetTickCount64();
    if (!IPC_ASSERT_MSG(ipc_timer_set_absolute(hTimer, due.QuadPart, &err),
                        "SetWaitableTimer(absolute +400ms) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "timer_waiter did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    elapsed = GetTickCount64() - start;
    ipc_out("timer absolute +400ms: child exit=%lu elapsed=%llu ms\n",
            (unsigned long)code, (unsigned long long)elapsed);
    IPC_ASSERT_MSG(code == 0, "timer_waiter failed: exit=%lu", (unsigned long)code);
    IPC_ASSERT_MSG(elapsed >= 200, "absolute timer fired too early: %llu ms",
                   (unsigned long long)elapsed);
    IPC_ASSERT_MSG(elapsed < 5000, "absolute timer took too long: %llu ms",
                   (unsigned long long)elapsed);

cleanup:
    if (hTimer != NULL) {
        CloseHandle(hTimer);
    }
    ipc_child_close(&child);
}

static DWORD WINAPI test_thread_proc(LPVOID param)
{
    DWORD sleep_ms = (DWORD)(ULONG_PTR)param;
    Sleep(sleep_ms);
    return 9;
}

static void process_and_thread_handle_wait(void)
{
    wchar_t args[128];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;
    HANDLE hOpen = NULL;

    ZeroMemory(&child, sizeof(child));
    swprintf(args, IPC_ARRAYSIZE(args), L"--child exit_code 150 23");
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn exit_code child failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    w = ipc_wait_process(child.process, 5000, &code, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "wait process failed: wait=%lu err=%lu (%ls)",
                        (unsigned long)w, (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 23, "child exit code=%lu (expected 23)", (unsigned long)code);

    hOpen = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, child.pid);
    if (IPC_ASSERT_WIN32(hOpen != NULL)) {
        DWORD code2 = 0;
        w = WaitForSingleObject(hOpen, 5000);
        IPC_ASSERT(w == WAIT_OBJECT_0);
        if (IPC_ASSERT_WIN32(GetExitCodeProcess(hOpen, &code2))) {
            IPC_ASSERT_MSG(code2 == 23, "OpenProcess exit code=%lu", (unsigned long)code2);
        }
        CloseHandle(hOpen);
        hOpen = NULL;
    }

    /* Same-process thread handle wait through OpenThread. */
    {
        DWORD tid = 0;
        HANDLE hThread = CreateThread(NULL, 0, test_thread_proc, (LPVOID)(ULONG_PTR)120, 0, &tid);
        if (IPC_ASSERT_WIN32(hThread != NULL)) {
            HANDLE hThreadOpen = OpenThread(SYNCHRONIZE | THREAD_QUERY_LIMITED_INFORMATION,
                                            FALSE, tid);
            if (IPC_ASSERT_WIN32(hThreadOpen != NULL)) {
                DWORD tcode = 0;
                w = WaitForSingleObject(hThreadOpen, 5000);
                IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "thread wait=%lu", (unsigned long)w);
                if (IPC_ASSERT_WIN32(GetExitCodeThread(hThreadOpen, &tcode))) {
                    IPC_ASSERT_MSG(tcode == 9, "thread exit code=%lu (expected 9)",
                                   (unsigned long)tcode);
                }
                CloseHandle(hThreadOpen);
            }
            CloseHandle(hThread);
        }
    }

cleanup:
    if (hOpen != NULL) {
        CloseHandle(hOpen);
    }
    ipc_child_close(&child);
}

static const ipc_test_case g_cases[] = {
    {"auto_reset_event_cross_process", auto_reset_event_cross_process},
    {"manual_reset_event_cross_process", manual_reset_event_cross_process},
    {"mutex_cross_process_contention", mutex_cross_process_contention},
    {"mutex_abandoned_after_owner_terminated", mutex_abandoned_after_owner_terminated},
    {"semaphore_cross_process_and_limits", semaphore_cross_process_and_limits},
    {"waitable_timer_relative_cross_process", waitable_timer_relative_cross_process},
    {"waitable_timer_absolute_cross_process", waitable_timer_absolute_cross_process},
    {"process_and_thread_handle_wait", process_and_thread_handle_wait},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_sync_objects", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
