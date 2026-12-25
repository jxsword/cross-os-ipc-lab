#include "ipc_lab/registry_ipc.h"

#include "ipc_lab/error.h"

static void ipc_reg_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

#define IPC_REG_ROOT L"Software\\IPCLab"

BOOL ipc_reg_make_sandbox(wchar_t *key_name, size_t cap, DWORD *err_out)
{
    wchar_t name[128];
    HKEY hkey = NULL;
    LONG rc;

    if (key_name == NULL || cap == 0) {
        ipc_reg_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"Reg");
    swprintf(key_name, cap, L"%ls\\%ls", IPC_REG_ROOT, name);
    rc = RegCreateKeyExW(HKEY_CURRENT_USER, key_name, 0, NULL, 0,
                         KEY_READ | KEY_SET_VALUE, NULL, &hkey, NULL);
    if (rc != ERROR_SUCCESS) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    RegCloseKey(hkey);
    ipc_reg_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_reg_delete_sandbox(const wchar_t *key_name, DWORD *err_out)
{
    LONG rc;

    if (key_name == NULL) {
        ipc_reg_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    rc = RegDeleteTreeW(HKEY_CURRENT_USER, key_name);
    if (rc != ERROR_SUCCESS && rc != ERROR_FILE_NOT_FOUND) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    RegDeleteKeyW(HKEY_CURRENT_USER, IPC_REG_ROOT);
    ipc_reg_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_reg_set_dword(const wchar_t *key_name, DWORD value, DWORD *err_out)
{
    HKEY hkey = NULL;
    LONG rc;

    if (key_name == NULL) {
        ipc_reg_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    rc = RegCreateKeyExW(HKEY_CURRENT_USER, key_name, 0, NULL, 0,
                         KEY_SET_VALUE, NULL, &hkey, NULL);
    if (rc != ERROR_SUCCESS) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    rc = RegSetValueExW(hkey, L"Counter", 0, REG_DWORD, (const BYTE *)&value,
                        sizeof(value));
    RegCloseKey(hkey);
    if (rc != ERROR_SUCCESS) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    ipc_reg_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_reg_get_dword(const wchar_t *key_name, DWORD *value_out,
                       DWORD *err_out)
{
    HKEY hkey = NULL;
    LONG rc;
    DWORD value = 0;
    DWORD len = sizeof(value);

    if (key_name == NULL || value_out == NULL) {
        ipc_reg_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    rc = RegOpenKeyExW(HKEY_CURRENT_USER, key_name, 0, KEY_READ, &hkey);
    if (rc != ERROR_SUCCESS) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    rc = RegQueryValueExW(hkey, L"Counter", NULL, NULL, (BYTE *)&value, &len);
    RegCloseKey(hkey);
    if (rc != ERROR_SUCCESS) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    *value_out = value;
    ipc_reg_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_reg_wait_change(const wchar_t *key_name, DWORD timeout_ms,
                         DWORD *err_out)
{
    HKEY hkey = NULL;
    LONG rc;
    DWORD filter = REG_NOTIFY_CHANGE_LAST_SET;
    HANDLE ev;
    DWORD w;

    if (key_name == NULL) {
        ipc_reg_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    rc = RegOpenKeyExW(HKEY_CURRENT_USER, key_name, 0, KEY_NOTIFY, &hkey);
    if (rc != ERROR_SUCCESS) {
        ipc_reg_err(err_out, (DWORD)rc);
        return FALSE;
    }
    ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (ev == NULL) {
        RegCloseKey(hkey);
        ipc_reg_err(err_out, GetLastError());
        return FALSE;
    }
    if (RegNotifyChangeKeyValue(hkey, FALSE, filter, ev, TRUE) != ERROR_SUCCESS) {
        w = GetLastError();
        CloseHandle(ev);
        RegCloseKey(hkey);
        ipc_reg_err(err_out, w);
        return FALSE;
    }
    w = WaitForSingleObject(ev, timeout_ms);
    CloseHandle(ev);
    RegCloseKey(hkey);
    ipc_reg_err(err_out, (w == WAIT_OBJECT_0) ? ERROR_SUCCESS : ERROR_TIMEOUT);
    return w == WAIT_OBJECT_0;
}
