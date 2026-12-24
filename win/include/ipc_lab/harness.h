#ifndef IPC_LAB_HARNESS_H
#define IPC_LAB_HARNESS_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

typedef struct ipc_child_process {
    HANDLE process; /* process handle, closed by ipc_child_close */
    HANDLE job;     /* job object with KILL_ON_JOB_CLOSE, closed by ipc_child_close */
    DWORD pid;
} ipc_child_process;

/*
 * Spawn the current test executable (exe == NULL) or an explicit executable.
 * args is the raw command line tail (e.g. L"--child server IPCLab_...").
 * inherit/handles: handles that must be inheritable and explicitly inherited.
 * The child is put into a Job Object with KILL_ON_JOB_CLOSE.
 */
BOOL ipc_child_spawn(const wchar_t *exe, const wchar_t *args,
                     const HANDLE *inherit_handles, DWORD inherit_count,
                     ipc_child_process *out, DWORD *err_out);

/* Like ipc_child_spawn, but redirects the child's standard handles through an
 * explicit PROC_THREAD_ATTRIBUTE_HANDLE_LIST (STARTF_USESTDHANDLES). */
BOOL ipc_child_spawn_stdio(const wchar_t *exe, const wchar_t *args,
                           HANDLE hStdInput, HANDLE hStdOutput, HANDLE hStdError,
                           ipc_child_process *out, DWORD *err_out);

/* Wait with timeout. On timeout the job is terminated and FALSE/ERROR_TIMEOUT is returned. */
BOOL ipc_child_wait(ipc_child_process *child, DWORD timeout_ms, DWORD *exit_code, DWORD *err_out);

void ipc_child_terminate(ipc_child_process *child);
void ipc_child_close(ipc_child_process *child);

BOOL ipc_make_inheritable(HANDLE h);

/* Temporary directory helpers rooted in %TEMP%. */
BOOL ipc_create_temp_dir(wchar_t *path, size_t cap, const wchar_t *tag);
BOOL ipc_delete_tree(const wchar_t *path);

#endif /* IPC_LAB_HARNESS_H */
