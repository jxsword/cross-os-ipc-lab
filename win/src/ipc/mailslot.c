#include "ipc_lab/mailslot.h"

static void ipc_ms_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_mailslot_create_server(const wchar_t *name, DWORD max_message_size,
                                DWORD read_timeout_ms, HANDLE *out, DWORD *err_out)
{
    HANDLE h;

    if (out == NULL || name == NULL || name[0] == L'\0') {
        ipc_ms_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    SetLastError(0);
    h = CreateMailslotW(name, max_message_size, read_timeout_ms, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_ms_err(err_out, GetLastError());
        return FALSE;
    }
    *out = h;
    ipc_ms_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_mailslot_get_info(HANDLE slot, DWORD *msg_count, DWORD *next_size,
                           DWORD *max_size, DWORD *timeout_ms, DWORD *err_out)
{
    DWORD count = 0;
    DWORD next = MAILSLOT_NO_MESSAGE;
    DWORD maxi = 0;
    DWORD tmo = 0;

    if (!GetMailslotInfo(slot, &maxi, &next, &count, &tmo)) {
        ipc_ms_err(err_out, GetLastError());
        return FALSE;
    }
    if (msg_count != NULL) {
        *msg_count = count;
    }
    if (next_size != NULL) {
        *next_size = next;
    }
    if (max_size != NULL) {
        *max_size = maxi;
    }
    if (timeout_ms != NULL) {
        *timeout_ms = tmo;
    }
    ipc_ms_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_mailslot_client_write(const wchar_t *name, const void *buf, DWORD len,
                               DWORD timeout_ms, DWORD *err_out)
{
    wchar_t path[512];
    HANDLE h;
    DWORD written = 0;
    ULONGLONG deadline;
    DWORD err;    if (name == NULL || name[0] == L'\0' || buf == NULL || len == 0) {
        ipc_ms_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    swprintf(path, IPC_ARRAYSIZE(path), L"\\\\.\\mailslot\\%ls", name);
    deadline = GetTickCount64() + timeout_ms;
    for (;;) {
        SetLastError(0);
        h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            break;
        }
        err = GetLastError();
        if (err != ERROR_SEM_TIMEOUT && err != ERROR_FILE_NOT_FOUND &&
            err != ERROR_PATH_NOT_FOUND) {
            ipc_ms_err(err_out, err);
            return FALSE;
        }
        if (err == ERROR_SEM_TIMEOUT || err == ERROR_FILE_NOT_FOUND ||
            err == ERROR_PATH_NOT_FOUND) {
            if (GetTickCount64() >= deadline) {
                ipc_ms_err(err_out, ERROR_TIMEOUT);
                return FALSE;
            }
            Sleep(20);
        }
    }
    if (!WriteFile(h, buf, len, &written, NULL) || written != len) {
        err = GetLastError();
        CloseHandle(h);
        ipc_ms_err(err_out, err);
        return FALSE;
    }
    CloseHandle(h);
    ipc_ms_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_mailslot_server_read(HANDLE slot, void *buf, DWORD buf_len,
                              DWORD timeout_ms, DWORD *bytes_read, DWORD *err_out)
{
    DWORD got = 0;

    if (bytes_read != NULL) {
        *bytes_read = 0;
    }
    /* A mailslot handle is signalled even when empty, so ReadFile itself is
     * the blocking primitive; it fails with ERROR_SEM_TIMEOUT after the
     * slot's read timeout when no message arrives. */
    SetLastError(0);
    if (!ReadFile(slot, buf, buf_len, &got, NULL)) {
        DWORD code = GetLastError();

        if (code == ERROR_SEM_TIMEOUT && timeout_ms != INFINITE) {
            code = ERROR_TIMEOUT;
        }
        ipc_ms_err(err_out, code);
        return FALSE;
    }
    if (bytes_read != NULL) {
        *bytes_read = got;
    }
    ipc_ms_err(err_out, ERROR_SUCCESS);
    return TRUE;
}
