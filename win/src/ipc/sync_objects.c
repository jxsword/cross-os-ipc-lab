#include "ipc_lab/sync_objects.h"

static void ipc_sync_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

HANDLE ipc_event_create(const wchar_t *name, BOOL manual_reset, BOOL initial_state, DWORD *err_out)
{
    HANDLE h;
    DWORD flags = 0;

    if (manual_reset) {
        flags |= CREATE_EVENT_MANUAL_RESET;
    }
    if (initial_state) {
        flags |= CREATE_EVENT_INITIAL_SET;
    }
    SetLastError(0);
    h = CreateEventExW(NULL, name, flags, EVENT_ALL_ACCESS);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

HANDLE ipc_event_open(const wchar_t *name, DWORD *err_out)
{
    HANDLE h = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, name);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

BOOL ipc_event_signal(HANDLE event_handle, DWORD *err_out)
{
    if (!SetEvent(event_handle)) {
        ipc_sync_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_event_reset(HANDLE event_handle, DWORD *err_out)
{
    if (!ResetEvent(event_handle)) {
        ipc_sync_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

HANDLE ipc_mutex_create(const wchar_t *name, BOOL initial_owner, DWORD *err_out)
{
    HANDLE h;
    DWORD flags = initial_owner ? CREATE_MUTEX_INITIAL_OWNER : 0;

    SetLastError(0);
    h = CreateMutexExW(NULL, name, flags, MUTEX_ALL_ACCESS);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

HANDLE ipc_mutex_open(const wchar_t *name, DWORD *err_out)
{
    HANDLE h = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, name);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

BOOL ipc_mutex_release(HANDLE mutex_handle, DWORD *err_out)
{
    if (!ReleaseMutex(mutex_handle)) {
        ipc_sync_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

HANDLE ipc_semaphore_create(const wchar_t *name, LONG initial_count, LONG max_count, DWORD *err_out)
{
    HANDLE h;

    SetLastError(0);
    h = CreateSemaphoreExW(NULL, initial_count, max_count, name, 0, SEMAPHORE_ALL_ACCESS);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

HANDLE ipc_semaphore_open(const wchar_t *name, DWORD *err_out)
{
    HANDLE h = OpenSemaphoreW(SYNCHRONIZE | SEMAPHORE_MODIFY_STATE, FALSE, name);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

BOOL ipc_semaphore_release(HANDLE semaphore_handle, LONG release_count,
                           LONG *previous_count, DWORD *err_out)
{
    if (!ReleaseSemaphore(semaphore_handle, release_count, previous_count)) {
        ipc_sync_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

HANDLE ipc_timer_create(const wchar_t *name, DWORD *err_out)
{
    HANDLE h;

    SetLastError(0);
    h = CreateWaitableTimerExW(NULL, name, 0, TIMER_ALL_ACCESS);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

HANDLE ipc_timer_open(const wchar_t *name, DWORD *err_out)
{
    HANDLE h = OpenWaitableTimerW(SYNCHRONIZE | TIMER_MODIFY_STATE, FALSE, name);
    if (h == NULL) {
        ipc_sync_err(err_out, GetLastError());
        return NULL;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return h;
}

BOOL ipc_timer_set_relative(HANDLE timer_handle, DWORD due_ms, DWORD *err_out)
{
    LARGE_INTEGER due;

    if (due_ms == 0) {
        ipc_sync_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    due.QuadPart = -((LONGLONG)due_ms * 10000LL);
    if (!SetWaitableTimer(timer_handle, &due, 0, NULL, NULL, FALSE)) {
        ipc_sync_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_timer_set_absolute(HANDLE timer_handle, ULONGLONG due_filetime_100ns, DWORD *err_out)
{
    LARGE_INTEGER due;

    if (due_filetime_100ns == 0) {
        ipc_sync_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    due.QuadPart = (LONGLONG)due_filetime_100ns;
    if (!SetWaitableTimer(timer_handle, &due, 0, NULL, NULL, FALSE)) {
        ipc_sync_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_sync_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

DWORD ipc_wait(HANDLE handle, DWORD timeout_ms, DWORD *err_out)
{
    DWORD w = WaitForSingleObject(handle, timeout_ms);
    if (w == WAIT_FAILED) {
        ipc_sync_err(err_out, GetLastError());
    } else {
        ipc_sync_err(err_out, ERROR_SUCCESS);
    }
    return w;
}

DWORD ipc_wait_process(HANDLE process, DWORD timeout_ms, DWORD *exit_code, DWORD *err_out)
{
    DWORD w = WaitForSingleObject(process, timeout_ms);

    if (w == WAIT_OBJECT_0) {
        DWORD code = 0;
        if (!GetExitCodeProcess(process, &code)) {
            ipc_sync_err(err_out, GetLastError());
            return WAIT_FAILED;
        }
        if (exit_code != NULL) {
            *exit_code = code;
        }
    }
    if (w == WAIT_FAILED) {
        ipc_sync_err(err_out, GetLastError());
    } else {
        ipc_sync_err(err_out, ERROR_SUCCESS);
    }
    return w;
}
