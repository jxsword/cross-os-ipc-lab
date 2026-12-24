#ifndef IPC_LAB_HANDLE_PASSING_H
#define IPC_LAB_HANDLE_PASSING_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* Handle inheritance flags and DuplicateHandle helpers (M02). */
BOOL ipc_handle_set_inheritable(HANDLE handle, BOOL inheritable, DWORD *err_out);

/* desired_access == 0 means DUPLICATE_SAME_ACCESS. */
BOOL ipc_duplicate_same_process(HANDLE source, DWORD desired_access, BOOL inherit,
                                HANDLE *out, DWORD *err_out);
BOOL ipc_duplicate_to_process(HANDLE source, HANDLE target_process, DWORD desired_access,
                              BOOL inherit, HANDLE *out, DWORD *err_out);
BOOL ipc_process_open_for_dup(DWORD pid, HANDLE *out, DWORD *err_out);

#endif /* IPC_LAB_HANDLE_PASSING_H */
