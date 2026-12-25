#include "ipc_lab/filesystem_ipc.h"

#include "ipc_lab/error.h"

static void ipc_fs_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_fs_write_locked(const wchar_t *path, const void *data, DWORD len,
                         DWORD *err_out)
{
    HANDLE h;
    DWORD written = 0;

    if (path == NULL || data == NULL || len == 0) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_fs_err(err_out, GetLastError());
        return FALSE;
    }
    if (!WriteFile(h, data, len, &written, NULL) || written != len) {
        ipc_fs_err(err_out, GetLastError());
        CloseHandle(h);
        return FALSE;
    }
    CloseHandle(h);
    ipc_fs_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_fs_read_exact(const wchar_t *path, void *buf, DWORD len,
                       DWORD timeout_ms, DWORD *err_out)
{
    HANDLE h;
    DWORD got = 0;
    DWORD w;

    if (path == NULL || buf == NULL || len == 0) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_fs_err(err_out, GetLastError());
        return FALSE;
    }
    w = WaitForSingleObject(h, timeout_ms);
    if (w != WAIT_OBJECT_0) {
        CloseHandle(h);
        ipc_fs_err(err_out, (w == WAIT_TIMEOUT) ? ERROR_IO_PENDING : GetLastError());
        return FALSE;
    }
    if (!ReadFile(h, buf, len, &got, NULL) || got != len) {
        ipc_fs_err(err_out, GetLastError());
        CloseHandle(h);
        return FALSE;
    }
    CloseHandle(h);
    ipc_fs_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_fs_atomic_replace(const wchar_t *src, const wchar_t *dest,
                          DWORD *err_out)
{
    if (src == NULL || dest == NULL) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    SetLastError(0);
    if (MoveFileExW(src, dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ipc_fs_err(err_out, ERROR_SUCCESS);
        return TRUE;
    }
    ipc_fs_err(err_out, GetLastError());
    return FALSE;
}

BOOL ipc_fs_lock_writer(const wchar_t *path, HANDLE *out, DWORD *err_out)
{
    HANDLE h;

    if (out == NULL || path == NULL) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_fs_err(err_out, GetLastError());
        return FALSE;
    }
    if (!LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, NULL)) {
        ipc_fs_err(err_out, GetLastError());
        CloseHandle(h);
        return FALSE;
    }
    *out = h;
    ipc_fs_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_fs_unlock(HANDLE h, DWORD *err_out)
{
    if (h == NULL) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (!UnlockFileEx(h, 0, 1, 0, NULL)) {
        ipc_fs_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_fs_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_fs_watch_dir(const wchar_t *dir, DWORD timeout_ms,
                      wchar_t *changed_name, size_t name_cap, DWORD *err_out)
{
    HANDLE hDir;
    OVERLAPPED ov;
    BYTE buf[4096];
    HANDLE ev;
    DWORD w;
    DWORD bytes = 0;
    BOOL ok = FALSE;

    if (dir == NULL || changed_name == NULL || name_cap == 0) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    changed_name[0] = L'\0';
    hDir = CreateFileW(dir, FILE_LIST_DIRECTORY,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING,
                       FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, NULL);
    if (hDir == INVALID_HANDLE_VALUE) {
        ipc_fs_err(err_out, GetLastError());
        return FALSE;
    }
    ZeroMemory(&ov, sizeof(ov));
    ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (ev == NULL) {
        ipc_fs_err(err_out, GetLastError());
        CloseHandle(hDir);
        return FALSE;
    }
    ov.hEvent = ev;
    if (!ReadDirectoryChangesW(hDir, buf, (DWORD)sizeof(buf), FALSE,
                              FILE_NOTIFY_CHANGE_FILE_NAME, NULL, &ov, NULL)) {
        DWORD code = GetLastError();

        CloseHandle(ev);
        CloseHandle(hDir);
        ipc_fs_err(err_out, code);
        return FALSE;
    }
    w = WaitForSingleObject(ev, timeout_ms);
    if (w == WAIT_OBJECT_0) {
        if (GetOverlappedResult(hDir, &ov, &bytes, FALSE) && bytes >= sizeof(FILE_NOTIFY_INFORMATION)) {
            const FILE_NOTIFY_INFORMATION *fni = (const FILE_NOTIFY_INFORMATION *)buf;
            DWORD chars = fni->FileNameLength / sizeof(wchar_t);

            ok = TRUE;
            if (chars >= name_cap) {
                chars = (DWORD)name_cap - 1;
            }
            memcpy(changed_name, fni->FileName, chars * sizeof(wchar_t));
            changed_name[chars] = L'\0';
        }
    }
    CancelIoEx(hDir, &ov);
    WaitForSingleObject(ev, 1000);
    CloseHandle(ev);
    CloseHandle(hDir);
    ipc_fs_err(err_out, ok ? ERROR_SUCCESS : ERROR_TIMEOUT);
    return ok;
}

BOOL ipc_fs_wait_change(const wchar_t *dir, DWORD timeout_ms, DWORD *err_out)
{
    HANDLE h;

    if (dir == NULL) {
        ipc_fs_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    h = FindFirstChangeNotificationW(dir, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_fs_err(err_out, GetLastError());
        return FALSE;
    }
    {
        DWORD w = WaitForSingleObject(h, timeout_ms);

        FindCloseChangeNotification(h);
        ipc_fs_err(err_out, (w == WAIT_OBJECT_0) ? ERROR_SUCCESS : ERROR_TIMEOUT);
        return w == WAIT_OBJECT_0;
    }
}
