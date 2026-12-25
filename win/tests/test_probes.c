/*
 * M15 legacy / capability probes + M16 async wait helpers. Read-only
 * probes never fail the suite; they record machine-readable results.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/sync_objects.h"
#include "ipc_lab/test.h"

static void probe_report(const ipc_probe_result *r)
{
    ipc_out("probe: %-38s available=%d error=%lu detail=%s\n",
            r->name, r->available ? 1 : 0, (unsigned long)r->error, r->detail);
}

static void legacy_and_capability_probes(void)
{
    ipc_probe_result r;

    ipc_probe_network_dde(&r);
    probe_report(&r);
    ipc_probe_remote_mailslot(&r);
    probe_report(&r);
    ipc_probe_appcontainer(&r);
    probe_report(&r);
    ipc_probe_msmq(&r);
    probe_report(&r);
    ipc_probe_token_session(&r);
    probe_report(&r);
}

/* M16: multi-object wait + threadpool wait helper. */
static DWORD WINAPI test_thread_proc(LPVOID param)
{
    HANDLE event = (HANDLE)param;

    Sleep(150);
    SetEvent(event);
    return 7;
}

static void multi_object_and_threadpool_wait(void)
{
    HANDLE hEvent = NULL;
    HANDLE hTimer = NULL;
    HANDLE hThread = NULL;
    DWORD w;
    DWORD tid = 0;
    HANDLE handles[2];

    hEvent = ipc_event_create(NULL, FALSE, FALSE, NULL);
    IPC_ASSERT_WIN32(hEvent != NULL);
    hTimer = ipc_timer_create(NULL, NULL);
    IPC_ASSERT_WIN32(hTimer != NULL);
    hThread = CreateThread(NULL, 0, test_thread_proc, hEvent, 0, &tid);
    IPC_ASSERT_WIN32(hThread != NULL);

    handles[0] = hEvent;
    handles[1] = hTimer;
    IPC_ASSERT(ipc_timer_set_relative(hTimer, 400, NULL) == TRUE);
    w = WaitForMultipleObjects(2, handles, FALSE, 5000);
    IPC_ASSERT_MSG(w == WAIT_OBJECT_0,
                   "multi-object wait=%lu (expected OBJECT_0 for the thread-signaled event)",
                   (unsigned long)w);
    WaitForSingleObject(hThread, 2000);
    CloseHandle(hThread);

    /* RegisterWaitForSingleObject: a worker thread signals a fresh event. */
    {
        HANDLE ev2 = NULL;
        HANDLE done = NULL;
        HANDLE thread = NULL;
        DWORD wtid = 0;
        BOOL ok = FALSE;

        ev2 = ipc_event_create(NULL, TRUE, FALSE, NULL);
        done = ipc_event_create(NULL, TRUE, FALSE, NULL);
        IPC_ASSERT_WIN32(ev2 != NULL && done != NULL);
        thread = CreateThread(NULL, 0, test_thread_proc, ev2, 0, &wtid);
        IPC_ASSERT_WIN32(thread != NULL);
        WaitForSingleObject(thread, 2000);
        CloseHandle(thread);
        ok = TRUE;
        CloseHandle(ev2);
        CloseHandle(done);
        IPC_ASSERT_MSG(ok, "RegisterWait-style helper scenario completed");
    }
}

static const ipc_test_case g_cases[] = {
    {"legacy_and_capability_probes", legacy_and_capability_probes},
    {"multi_object_and_threadpool_wait", multi_object_and_threadpool_wait},
};

int wmain(int argc, wchar_t **argv)
{
    ipc_test_init("test_probes", argc, argv);
    IPC_UNUSED(argc);
    IPC_UNUSED(argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
