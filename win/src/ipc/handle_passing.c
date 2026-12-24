#include "ipc_lab/handle_passing.h"

static void ipc_hp_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_handle_set_inheritable(HANDLE handle, BOOL inheritable, DWORD *err_out)
{
    DWORD flags = inheritable ? HANDLE_FLAG_INHERIT : 0;

    if (!SetHandleInformation(handle, HANDLE_FLAG_INHERIT, flags)) {
        ipc_hp_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_hp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_duplicate_same_process(HANDLE source, DWORD desired_access, BOOL inherit,
                                HANDLE *out, DWORD *err_out)
{
    HANDLE dup = NULL;
    DWORD options = (desired_access == 0) ? DUPLICATE_SAME_ACCESS : 0;

    if (out == NULL) {
        ipc_hp_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    if (!DuplicateHandle(GetCurrentProcess(), source, GetCurrentProcess(), &dup,
                         desired_access, inherit ? TRUE : FALSE, options)) {
        ipc_hp_err(err_out, GetLastError());
        return FALSE;
    }
    *out = dup;
    ipc_hp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_duplicate_to_process(HANDLE source, HANDLE target_process, DWORD desired_access,
                              BOOL inherit, HANDLE *out, DWORD *err_out)
{
    HANDLE dup = NULL;
    DWORD options = (desired_access == 0) ? DUPLICATE_SAME_ACCESS : 0;

    if (out == NULL || target_process == NULL) {
        ipc_hp_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    if (!DuplicateHandle(GetCurrentProcess(), source, target_process, &dup,
                         desired_access, inherit ? TRUE : FALSE, options)) {
        ipc_hp_err(err_out, GetLastError());
        return FALSE;
    }
    *out = dup;
    ipc_hp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_process_open_for_dup(DWORD pid, HANDLE *out, DWORD *err_out)
{
    HANDLE h;

    if (out == NULL) {
        ipc_hp_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    h = OpenProcess(PROCESS_DUP_HANDLE, FALSE, pid);
    if (h == NULL) {
        ipc_hp_err(err_out, GetLastError());
        return FALSE;
    }
    *out = h;
    ipc_hp_err(err_out, ERROR_SUCCESS);
    return TRUE;
}
