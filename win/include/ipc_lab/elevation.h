#ifndef IPC_LAB_ELEVATION_H
#define IPC_LAB_ELEVATION_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

typedef struct ipc_token_info {
    BOOL elevated;           /* TokenElevation.TokenIsElevated */
    DWORD elevation_type;    /* TokenElevationTypeDefault / Full / Limited */
    BOOL in_admin_group;     /* Administrators group enabled in current token */
    BOOL has_create_global;  /* SeCreateGlobalPrivilege present in token (enabled or disabled) */
    BOOL enabled_create_global;
    BOOL has_impersonate;    /* SeImpersonatePrivilege present in token */
    BOOL enabled_impersonate;
    DWORD privilege_count;
} ipc_token_info;

BOOL ipc_query_token_info(ipc_token_info *info);
void ipc_token_info_print(const ipc_token_info *info);
BOOL ipc_is_process_elevated(void);

/* Enables a privilege on the current process token; succeeds only if AdjustTokenPrivileges assigned it. */
BOOL ipc_enable_privilege(const wchar_t *name, BOOL *was_enabled);

typedef struct ipc_elevation_result {
    BOOL launched;
    BOOL cancelled;  /* ShellExecuteExW failed with ERROR_CANCELLED (1223) */
    BOOL timed_out;
    DWORD exit_code;
    DWORD last_error;
} ipc_elevation_result;

/*
 * Runs an elevated worker via ShellExecuteExW(lpVerb=L"runas").
 * Shows at most one UAC prompt (no retry loop). The caller must ensure the
 * environment flag IPC_LAB_ALLOW_ELEVATION=1 was checked before calling.
 */
BOOL ipc_run_elevated_worker(const wchar_t *exe, const wchar_t *args,
                             DWORD timeout_ms, ipc_elevation_result *result);

#endif /* IPC_LAB_ELEVATION_H */
