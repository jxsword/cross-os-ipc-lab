#include "ipc_lab/named_pipe.h"
#include "ipc_lab/error.h"

static void ipc_np_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_named_pipe_server_create(const wchar_t *name, DWORD open_mode, DWORD pipe_mode,
                                  DWORD max_instances, const SECURITY_ATTRIBUTES *sa,
                                  HANDLE *out, DWORD *err_out)
{
    HANDLE h;

    if (out == NULL || name == NULL || name[0] == L'\0') {
        ipc_np_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    SetLastError(0);
    h = CreateNamedPipeW(name, open_mode, pipe_mode, max_instances, 65536, 65536,
                         NMPWAIT_WAIT_FOREVER, (LPSECURITY_ATTRIBUTES)sa);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_np_err(err_out, GetLastError());
        return FALSE;
    }
    *out = h;
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_named_pipe_client_connect(const wchar_t *name, DWORD desired_access,
                                   DWORD timeout_ms, HANDLE *out, DWORD *err_out)
{
    HANDLE h;
    ULONGLONG deadline;
    DWORD err;

    if (out == NULL || name == NULL || name[0] == L'\0') {
        ipc_np_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *out = NULL;
    deadline = GetTickCount64() + timeout_ms;
    for (;;) {
        ULONGLONG now = GetTickCount64();
        DWORD remain = (DWORD)(deadline > now ? deadline - now : 0);

        SetLastError(0);
        h = CreateFileW(name, desired_access, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            *out = h;
            ipc_np_err(err_out, ERROR_SUCCESS);
            return TRUE;
        }
        err = GetLastError();
        if (err != ERROR_PIPE_BUSY && err != ERROR_FILE_NOT_FOUND &&
            err != ERROR_PATH_NOT_FOUND) {
            ipc_np_err(err_out, err);
            return FALSE;
        }
        /* All instances are busy (or the server has not created the pipe yet):
         * wait until the server disconnects a client / creates the pipe. */
        if (!WaitNamedPipeW(name, remain)) {
            err = GetLastError();
            if ((err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) &&
                GetTickCount64() < deadline) {
                Sleep(20);
                continue;
            }
            ipc_np_err(err_out, err == ERROR_SEM_TIMEOUT ? ERROR_TIMEOUT : err);
            return FALSE;
        }
    }
}

BOOL ipc_named_pipe_accept(HANDLE server, DWORD timeout_ms, DWORD *err_out)
{
    DWORD w = WaitForSingleObject(server, timeout_ms);

    if (w == WAIT_OBJECT_0) {
        if (ConnectNamedPipe(server, NULL)) {
            ipc_np_err(err_out, ERROR_SUCCESS);
            return TRUE;
        }
        /* ERROR_PIPE_CONNECTED: a client is already connected (race window). */
        DWORD code = GetLastError();
        if (code == ERROR_PIPE_CONNECTED) {
            ipc_np_err(err_out, ERROR_SUCCESS);
            return TRUE;
        }
        ipc_np_err(err_out, code);
        return FALSE;
    }
    if (w == WAIT_TIMEOUT) {
        ipc_np_err(err_out, ERROR_TIMEOUT);
        return FALSE;
    }
    ipc_np_err(err_out, GetLastError());
    return FALSE;
}

BOOL ipc_named_pipe_disconnect(HANDLE server, DWORD *err_out)
{
    if (!DisconnectNamedPipe(server)) {
        ipc_np_err(err_out, GetLastError());
        return FALSE;
    }
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

static BOOL ipc_np_write_all(HANDLE h, const void *buf, DWORD len, DWORD *err_out)
{
    const unsigned char *p = (const unsigned char *)buf;
    DWORD off = 0;

    while (off < len) {
        DWORD written = 0;
        DWORD w = WaitForSingleObject(h, 60000);

        if (w != WAIT_OBJECT_0) {
            ipc_np_err(err_out, w == WAIT_TIMEOUT ? ERROR_IO_PENDING : GetLastError());
            return FALSE;
        }
        if (!WriteFile(h, p + off, len - off, &written, NULL) || written == 0) {
            ipc_np_err(err_out, GetLastError());
            return FALSE;
        }
        off += written;
    }
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_named_pipe_server_write_all(HANDLE server, const void *buf, DWORD len, DWORD *err_out)
{
    return ipc_np_write_all(server, buf, len, err_out);
}

BOOL ipc_named_pipe_client_write_all(HANDLE client, const void *buf, DWORD len, DWORD *err_out)
{
    return ipc_np_write_all(client, buf, len, err_out);
}

static BOOL ipc_np_read_exact(HANDLE h, void *buf, DWORD len, DWORD timeout_ms, DWORD *err_out)
{
    unsigned char *p = (unsigned char *)buf;
    DWORD off = 0;

    while (off < len) {
        DWORD got = 0;
        DWORD w = WaitForSingleObject(h, timeout_ms);

        if (w == WAIT_TIMEOUT) {
            ipc_np_err(err_out, ERROR_IO_PENDING);
            return FALSE;
        }
        if (w != WAIT_OBJECT_0) {
            ipc_np_err(err_out, GetLastError());
            return FALSE;
        }
        timeout_ms = INFINITE;
        if (!ReadFile(h, p + off, len - off, &got, NULL) || got == 0) {
            ipc_np_err(err_out, GetLastError());
            return FALSE;
        }
        off += got;
    }
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_named_pipe_server_read_exact(HANDLE server, void *buf, DWORD len,
                                      DWORD timeout_ms, DWORD *err_out)
{
    return ipc_np_read_exact(server, buf, len, timeout_ms, err_out);
}

BOOL ipc_named_pipe_client_read_exact(HANDLE client, void *buf, DWORD len,
                                      DWORD timeout_ms, DWORD *err_out)
{
    return ipc_np_read_exact(client, buf, len, timeout_ms, err_out);
}

BOOL ipc_named_pipe_server_read_message(HANDLE server, void *buf, DWORD buf_len,
                                        DWORD timeout_ms, DWORD *bytes_read, DWORD *err_out)
{
    DWORD got = 0;
    DWORD w;

    if (bytes_read != NULL) {
        *bytes_read = 0;
    }
    w = WaitForSingleObject(server, timeout_ms);
    if (w == WAIT_TIMEOUT) {
        ipc_np_err(err_out, ERROR_IO_PENDING);
        return FALSE;
    }
    if (w != WAIT_OBJECT_0) {
        ipc_np_err(err_out, GetLastError());
        return FALSE;
    }
    if (!ReadFile(server, buf, buf_len, &got, NULL)) {
        DWORD code = GetLastError();
        if (code == ERROR_MORE_DATA && bytes_read != NULL) {
            *bytes_read = got;
        }
        ipc_np_err(err_out, code);
        return FALSE;
    }
    if (bytes_read != NULL) {
        *bytes_read = got;
    }
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_named_pipe_server_write_message(HANDLE server, const void *buf, DWORD len,
                                         DWORD *err_out)
{
    return ipc_np_write_all(server, buf, len, err_out);
}

BOOL ipc_named_pipe_query(HANDLE pipe, DWORD *state, DWORD *cur_instances,
                          DWORD *max_instances, DWORD *flags_out, DWORD *client_pid,
                          DWORD *err_out)
{
    DWORD flags = 0;
    DWORD cur = 0;
    DWORD maxi = 0;

    if (!GetNamedPipeHandleStateW(pipe, &flags, &cur, &maxi, NULL, NULL, 0)) {
        ipc_np_err(err_out, GetLastError());
        return FALSE;
    }
    if (state != NULL) {
        *state = flags;
    }
    if (cur_instances != NULL) {
        *cur_instances = cur;
    }
    if (max_instances != NULL) {
        *max_instances = maxi;
    }
    if (flags_out != NULL) {
        *flags_out = flags;
    }
    if (client_pid != NULL) {
        *client_pid = 0; /* lpUserName not queried here */
    }
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_named_pipe_impersonate_probe(HANDLE server, DWORD *err_out)
{
    if (!ImpersonateNamedPipeClient(server)) {
        DWORD code = GetLastError();
        if (code == ERROR_PRIVILEGE_NOT_HELD || code == ERROR_CANT_ACCESS_DOMAIN_INFO) {
            ipc_out("named pipe: ImpersonateNamedPipeClient failed as expected without "
                    "SeImpersonatePrivilege: %lu (%ls)\n",
                    (unsigned long)code, ipc_format_win32(code));
        }
        ipc_np_err(err_out, code);
        return FALSE;
    }
    ipc_out("named pipe: ImpersonateNamedPipeClient succeeded\n");
    RevertToSelf();
    ipc_np_err(err_out, ERROR_SUCCESS);
    return TRUE;
}
