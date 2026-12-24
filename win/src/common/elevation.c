#include "ipc_lab/elevation.h"
#include "ipc_lab/error.h"

#include <shellapi.h>

BOOL ipc_query_token_info(ipc_token_info *info)
{
    HANDLE token = NULL;
    DWORD len = 0;
    TOKEN_ELEVATION elevation;
    TOKEN_ELEVATION_TYPE elevation_type = TokenElevationTypeDefault;
    BYTE *priv_buf = NULL;
    TOKEN_PRIVILEGES *privs;
    SID_IDENTIFIER_AUTHORITY nt_auth = SECURITY_NT_AUTHORITY;
    PSID admin_sid = NULL;
    BOOL in_admin = FALSE;
    DWORD i;
    BOOL ok = FALSE;

    if (info == NULL) {
        return FALSE;
    }
    ZeroMemory(info, sizeof(*info));

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return FALSE;
    }

    len = 0;
    if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &len)) {
        info->elevated = elevation.TokenIsElevated ? TRUE : FALSE;
    }
    len = 0;
    if (GetTokenInformation(token, TokenElevationType, &elevation_type, sizeof(elevation_type), &len)) {
        info->elevation_type = (DWORD)elevation_type;
    }

    if (AllocateAndInitializeSid(&nt_auth, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &admin_sid)) {
        if (CheckTokenMembership(NULL, admin_sid, &in_admin)) {
            info->in_admin_group = in_admin ? TRUE : FALSE;
        }
        FreeSid(admin_sid);
    }

    GetTokenInformation(token, TokenPrivileges, NULL, 0, &len);
    if (len == 0) {
        len = sizeof(TOKEN_PRIVILEGES) + 64 * sizeof(LUID_AND_ATTRIBUTES);
    }
    priv_buf = (BYTE *)HeapAlloc(GetProcessHeap(), 0, len);
    if (priv_buf != NULL && GetTokenInformation(token, TokenPrivileges, priv_buf, len, &len)) {
        privs = (TOKEN_PRIVILEGES *)priv_buf;
        info->privilege_count = privs->PrivilegeCount;
        for (i = 0; i < privs->PrivilegeCount; i++) {
            wchar_t name[128];
            DWORD name_len = (DWORD)IPC_ARRAYSIZE(name);
            if (!LookupPrivilegeNameW(NULL, &privs->Privileges[i].Luid, name, &name_len)) {
                continue;
            }
            if (_wcsicmp(name, SE_CREATE_GLOBAL_NAME) == 0) {
                info->has_create_global = TRUE;
                if (privs->Privileges[i].Attributes & SE_PRIVILEGE_ENABLED) {
                    info->enabled_create_global = TRUE;
                }
            } else if (_wcsicmp(name, SE_IMPERSONATE_NAME) == 0) {
                info->has_impersonate = TRUE;
                if (privs->Privileges[i].Attributes & SE_PRIVILEGE_ENABLED) {
                    info->enabled_impersonate = TRUE;
                }
            }
        }
        ok = TRUE;
    }
    if (priv_buf != NULL) {
        HeapFree(GetProcessHeap(), 0, priv_buf);
    }
    CloseHandle(token);
    return ok;
}

void ipc_token_info_print(const ipc_token_info *info)
{
    if (info == NULL) {
        return;
    }
    ipc_out("token: elevated=%d elevation_type=%lu in_admin_group=%d privileges=%lu "
            "SeCreateGlobalPrivilege(present=%d enabled=%d) "
            "SeImpersonatePrivilege(present=%d enabled=%d)\n",
            info->elevated ? 1 : 0, (unsigned long)info->elevation_type,
            info->in_admin_group ? 1 : 0, (unsigned long)info->privilege_count,
            info->has_create_global ? 1 : 0, info->enabled_create_global ? 1 : 0,
            info->has_impersonate ? 1 : 0, info->enabled_impersonate ? 1 : 0);
}

BOOL ipc_is_process_elevated(void)
{
    HANDLE token = NULL;
    TOKEN_ELEVATION elevation;
    DWORD len = 0;
    BOOL result = FALSE;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return FALSE;
    }
    if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &len)) {
        result = elevation.TokenIsElevated ? TRUE : FALSE;
    }
    CloseHandle(token);
    return result;
}

BOOL ipc_enable_privilege(const wchar_t *name, BOOL *was_enabled)
{
    HANDLE token = NULL;
    LUID luid;
    TOKEN_PRIVILEGES tp;
    DWORD len = 0;
    DWORD i;
    BYTE *buf = NULL;
    BOOL ok = FALSE;

    if (was_enabled != NULL) {
        *was_enabled = FALSE;
    }
    if (name == NULL || !LookupPrivilegeValueW(NULL, name, &luid)) {
        return FALSE;
    }
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_ADJUST_PRIVILEGES, &token)) {
        return FALSE;
    }

    GetTokenInformation(token, TokenPrivileges, NULL, 0, &len);
    if (len > 0) {
        buf = (BYTE *)HeapAlloc(GetProcessHeap(), 0, len);
        if (buf != NULL && GetTokenInformation(token, TokenPrivileges, buf, len, &len)) {
            TOKEN_PRIVILEGES *privs = (TOKEN_PRIVILEGES *)buf;
            for (i = 0; i < privs->PrivilegeCount; i++) {
                if (privs->Privileges[i].Luid.LowPart == luid.LowPart &&
                    privs->Privileges[i].Luid.HighPart == luid.HighPart) {
                    if (was_enabled != NULL) {
                        *was_enabled = (privs->Privileges[i].Attributes & SE_PRIVILEGE_ENABLED) ? TRUE : FALSE;
                    }
                    break;
                }
            }
        }
    }
    if (buf != NULL) {
        HeapFree(GetProcessHeap(), 0, buf);
    }

    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), NULL, NULL)) {
        DWORD err = GetLastError();
        ok = (err == ERROR_SUCCESS);
    }
    CloseHandle(token);
    return ok;
}

BOOL ipc_run_elevated_worker(const wchar_t *exe, const wchar_t *args,
                             DWORD timeout_ms, ipc_elevation_result *result)
{
    SHELLEXECUTEINFOW sei;
    DWORD w;
    DWORD exit_code = 0;

    if (result == NULL) {
        return FALSE;
    }
    ZeroMemory(result, sizeof(*result));
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = (exe != NULL) ? exe : NULL;
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;

    if (exe == NULL) {
        result->last_error = ERROR_INVALID_PARAMETER;
        return FALSE;
    }
    if (!ShellExecuteExW(&sei)) {
        result->last_error = GetLastError();
        result->cancelled = (result->last_error == ERROR_CANCELLED) ? TRUE : FALSE;
        return FALSE;
    }
    result->launched = TRUE;
    if (sei.hProcess == NULL) {
        result->exit_code = 0;
        return TRUE;
    }
    w = WaitForSingleObject(sei.hProcess, timeout_ms);
    if (w == WAIT_OBJECT_0) {
        if (GetExitCodeProcess(sei.hProcess, &exit_code)) {
            result->exit_code = exit_code;
        } else {
            result->last_error = GetLastError();
        }
        CloseHandle(sei.hProcess);
        return TRUE;
    }
    if (w == WAIT_TIMEOUT) {
        result->timed_out = TRUE;
        /* Best effort: an unelevated parent may not be allowed to terminate the worker. */
        TerminateProcess(sei.hProcess, 124);
        WaitForSingleObject(sei.hProcess, 2000);
        result->last_error = ERROR_TIMEOUT;
    } else {
        result->last_error = GetLastError();
    }
    CloseHandle(sei.hProcess);
    return FALSE;
}
