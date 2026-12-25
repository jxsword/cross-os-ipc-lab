#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"

static BOOL ipc_w_append(wchar_t *buf, size_t cap, const wchar_t *text)
{
    size_t len = wcslen(buf);
    size_t add = wcslen(text);
    if (len + add + 1 > cap) {
        return FALSE;
    }
    memcpy(buf + len, text, (add + 1) * sizeof(wchar_t));
    return TRUE;
}

BOOL ipc_make_inheritable(HANDLE h)
{
    return SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
}

static BOOL ipc_child_spawn_ex(const wchar_t *exe, const wchar_t *args,
                               const HANDLE *inherit_handles, DWORD inherit_count,
                               STARTUPINFOEXW *si_pre, ipc_child_process *out, DWORD *err_out)
{
    wchar_t exe_path[MAX_PATH * 4];
    wchar_t cmdline[8192];
    STARTUPINFOEXW si;
    PROCESS_INFORMATION pi;
    LPPROC_THREAD_ATTRIBUTE_LIST attrs = NULL;
    SIZE_T attr_size = 0;
    HANDLE job = NULL;
    BOOL use_list = (inherit_handles != NULL && inherit_count > 0);
    BOOL ok = FALSE;
    DWORD err = ERROR_SUCCESS;

    if (out == NULL) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    ZeroMemory(out, sizeof(*out));
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    if (si_pre != NULL) {
        CopyMemory(&si, si_pre, sizeof(si));
    }

    if (exe == NULL) {
        DWORD n = GetModuleFileNameW(NULL, exe_path, (DWORD)IPC_ARRAYSIZE(exe_path));
        if (n == 0 || n >= IPC_ARRAYSIZE(exe_path)) {
            err = (n == 0) ? GetLastError() : ERROR_INSUFFICIENT_BUFFER;
            goto cleanup;
        }
        exe = exe_path;
    }

    cmdline[0] = L'\0';
    if (!ipc_w_append(cmdline, IPC_ARRAYSIZE(cmdline), L"\"") ||
        !ipc_w_append(cmdline, IPC_ARRAYSIZE(cmdline), exe) ||
        !ipc_w_append(cmdline, IPC_ARRAYSIZE(cmdline), L"\"")) {
        err = ERROR_INSUFFICIENT_BUFFER;
        goto cleanup;
    }
    if (args != NULL && args[0] != L'\0') {
        if (!ipc_w_append(cmdline, IPC_ARRAYSIZE(cmdline), L" ") ||
            !ipc_w_append(cmdline, IPC_ARRAYSIZE(cmdline), args)) {
            err = ERROR_INSUFFICIENT_BUFFER;
            goto cleanup;
        }
    }

    si.StartupInfo.cb = use_list ? sizeof(STARTUPINFOEXW) : sizeof(STARTUPINFO);
    if (use_list) {
        SIZE_T i;
        for (i = 0; i < inherit_count; i++) {
            if (!ipc_make_inheritable(inherit_handles[i])) {
                err = GetLastError();
                goto cleanup;
            }
        }
        InitializeProcThreadAttributeList(NULL, 1, 0, &attr_size);
        attrs = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0, attr_size);
        if (attrs == NULL) {
            err = ERROR_NOT_ENOUGH_MEMORY;
            goto cleanup;
        }
        if (!InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size)) {
            err = GetLastError();
            goto cleanup;
        }
        if (!UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                       (PVOID)inherit_handles,
                                       (SIZE_T)inherit_count * sizeof(HANDLE),
                                       NULL, NULL)) {
            err = GetLastError();
            goto cleanup;
        }
        si.lpAttributeList = attrs;
    }

    job = CreateJobObjectW(NULL, NULL);
    if (job == NULL) {
        err = GetLastError();
        goto cleanup;
    }
    {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
        ZeroMemory(&info, sizeof(info));
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info))) {
            err = GetLastError();
            goto cleanup;
        }
    }

    {
        DWORD flags = CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT;
        if (use_list) {
            flags |= EXTENDED_STARTUPINFO_PRESENT;
        }
        if (!CreateProcessW(exe, cmdline, NULL, NULL, use_list ? TRUE : FALSE,
                            flags, NULL, NULL, &si.StartupInfo, &pi)) {
            err = GetLastError();
            goto cleanup;
        }
    }

    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        err = GetLastError();
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        goto cleanup;
    }

    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    out->process = pi.hProcess;
    out->job = job;
    out->pid = pi.dwProcessId;
    job = NULL; /* ownership transferred */
    ok = TRUE;

cleanup:
    if (attrs != NULL) {
        DeleteProcThreadAttributeList(attrs);
        HeapFree(GetProcessHeap(), 0, attrs);
    }
    if (job != NULL) {
        CloseHandle(job);
    }
    if (!ok && err_out != NULL) {
        *err_out = err;
    }
    return ok;
}

BOOL ipc_child_spawn(const wchar_t *exe, const wchar_t *args,
                     const HANDLE *inherit_handles, DWORD inherit_count,
                     ipc_child_process *out, DWORD *err_out)
{
    STARTUPINFOEXW pre;

    ZeroMemory(&pre, sizeof(pre));
    return ipc_child_spawn_ex(exe, args, inherit_handles, inherit_count, &pre, out, err_out);
}

BOOL ipc_child_spawn_stdio(const wchar_t *exe, const wchar_t *args,
                           HANDLE hStdInput, HANDLE hStdOutput, HANDLE hStdError,
                           ipc_child_process *out, DWORD *err_out)
{
    STARTUPINFOEXW pre;
    HANDLE std_handles[3];
    DWORD count = 0;

    ZeroMemory(&pre, sizeof(pre));
    pre.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    if (hStdInput != NULL) {
        pre.StartupInfo.hStdInput = hStdInput;
        std_handles[count++] = hStdInput;
    }
    if (hStdOutput != NULL) {
        pre.StartupInfo.hStdOutput = hStdOutput;
        std_handles[count++] = hStdOutput;
    }
    if (hStdError != NULL) {
        pre.StartupInfo.hStdError = hStdError;
        std_handles[count++] = hStdError;
    }
    return ipc_child_spawn_ex(exe, args, std_handles, count, &pre, out, err_out);
}

BOOL ipc_child_wait(ipc_child_process *child, DWORD timeout_ms, DWORD *exit_code, DWORD *err_out)
{
    DWORD w;
    DWORD code = 0;

    if (child == NULL || child->process == NULL) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return FALSE;
    }
    w = WaitForSingleObject(child->process, timeout_ms);
    if (w == WAIT_OBJECT_0) {
        if (GetExitCodeProcess(child->process, &code)) {
            if (exit_code != NULL) {
                *exit_code = code;
            }
            return TRUE;
        }
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    if (w == WAIT_TIMEOUT) {
        ipc_child_terminate(child);
        WaitForSingleObject(child->process, 5000);
        if (err_out != NULL) {
            *err_out = ERROR_TIMEOUT;
        }
        return FALSE;
    }
    if (err_out != NULL) {
        *err_out = GetLastError();
    }
    return FALSE;
}

void ipc_child_terminate(ipc_child_process *child)
{
    if (child == NULL) {
        return;
    }
    if (child->job != NULL) {
        TerminateJobObject(child->job, 1);
    } else if (child->process != NULL) {
        TerminateProcess(child->process, 1);
    }
}

void ipc_child_close(ipc_child_process *child)
{
    if (child == NULL) {
        return;
    }
    if (child->job != NULL) {
        CloseHandle(child->job); /* KILL_ON_JOB_CLOSE reaps any survivor */
        child->job = NULL;
    }
    if (child->process != NULL) {
        CloseHandle(child->process);
        child->process = NULL;
    }
}

BOOL ipc_create_temp_dir(wchar_t *path, size_t cap, const wchar_t *tag)
{
    wchar_t base[MAX_PATH * 2];
    wchar_t name[128];
    DWORD n;
    int attempt;

    if (path == NULL || cap == 0) {
        return FALSE;
    }
    n = GetTempPathW((DWORD)IPC_ARRAYSIZE(base), base);
    if (n == 0 || n >= IPC_ARRAYSIZE(base)) {
        return FALSE;
    }
    for (attempt = 0; attempt < 16; attempt++) {
        ipc_make_unique_name(name, IPC_ARRAYSIZE(name), (tag != NULL) ? tag : L"ipc-lab");
        swprintf(path, cap, L"%ls%ls", base, name);
        if (CreateDirectoryW(path, NULL)) {
            return TRUE;
        }
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            return FALSE;
        }
    }
    path[0] = L'\0';
    return FALSE;
}

BOOL ipc_delete_tree(const wchar_t *path)
{
    DWORD attrs;
    WIN32_FILE_ATTRIBUTE_DATA data;

    if (path == NULL || path[0] == L'\0') {
        return TRUE;
    }
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
        return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
    }
    attrs = data.dwFileAttributes;
    if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
        wchar_t pattern[MAX_PATH * 4];
        WIN32_FIND_DATAW fd;
        HANDLE find;
        BOOL ok = TRUE;
        swprintf(pattern, IPC_ARRAYSIZE(pattern), L"%ls\\*", path);
        find = FindFirstFileW(pattern, &fd);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
                    continue;
                }
                {
                    wchar_t child[MAX_PATH * 4];
                    swprintf(child, IPC_ARRAYSIZE(child), L"%ls\\%ls", path, fd.cFileName);
                    if (!ipc_delete_tree(child)) {
                        ok = FALSE;
                    }
                }
            } while (FindNextFileW(find, &fd));
            FindClose(find);
        }
        SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
        if (!RemoveDirectoryW(path)) {
            DWORD code = GetLastError();

            ipc_out("ipc_delete_tree: RemoveDirectoryW(%ls) failed: %lu (%ls)\n",
                    path, (unsigned long)code, ipc_format_win32(code));
            ok = FALSE;
        }
        return ok;
    }
    SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    return DeleteFileW(path);
}
