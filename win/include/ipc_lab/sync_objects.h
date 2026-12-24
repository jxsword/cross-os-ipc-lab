#ifndef IPC_LAB_SYNC_OBJECTS_H
#define IPC_LAB_SYNC_OBJECTS_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/*
 * Thin wrappers around named kernel synchronization objects (M01).
 * Names may be NULL for anonymous objects or use the Local\ / Global\ prefixes.
 * On failure the wrapper returns NULL / FALSE and stores GetLastError() in *err_out.
 */
HANDLE ipc_event_create(const wchar_t *name, BOOL manual_reset, BOOL initial_state, DWORD *err_out);
HANDLE ipc_event_open(const wchar_t *name, DWORD *err_out);
BOOL ipc_event_signal(HANDLE event_handle, DWORD *err_out);
BOOL ipc_event_reset(HANDLE event_handle, DWORD *err_out);

HANDLE ipc_mutex_create(const wchar_t *name, BOOL initial_owner, DWORD *err_out);
HANDLE ipc_mutex_open(const wchar_t *name, DWORD *err_out);
BOOL ipc_mutex_release(HANDLE mutex_handle, DWORD *err_out);

HANDLE ipc_semaphore_create(const wchar_t *name, LONG initial_count, LONG max_count, DWORD *err_out);
HANDLE ipc_semaphore_open(const wchar_t *name, DWORD *err_out);
BOOL ipc_semaphore_release(HANDLE semaphore_handle, LONG release_count,
                           LONG *previous_count, DWORD *err_out);

HANDLE ipc_timer_create(const wchar_t *name, DWORD *err_out);
HANDLE ipc_timer_open(const wchar_t *name, DWORD *err_out);
BOOL ipc_timer_set_relative(HANDLE timer_handle, DWORD due_ms, DWORD *err_out);
BOOL ipc_timer_set_absolute(HANDLE timer_handle, ULONGLONG due_filetime_100ns, DWORD *err_out);

/* Wait helpers. ipc_wait returns a WAIT_* value; WAIT_FAILED sets *err_out. */
DWORD ipc_wait(HANDLE handle, DWORD timeout_ms, DWORD *err_out);
DWORD ipc_wait_process(HANDLE process, DWORD timeout_ms, DWORD *exit_code, DWORD *err_out);

#endif /* IPC_LAB_SYNC_OBJECTS_H */
