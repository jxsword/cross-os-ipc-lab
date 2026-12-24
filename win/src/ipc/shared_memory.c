#include "ipc_lab/shared_memory.h"

#include <aclapi.h>
#include <sddl.h>

static void ipc_sm_err(DWORD *err_out, DWORD err)
{
    if (err_out != NULL) {
        *err_out = err;
    }
}

BOOL ipc_section_create(const wchar_t *name, SIZE_T size,
                        const SECURITY_ATTRIBUTES *sa, ipc_section *out, DWORD *err_out)
{
    HANDLE mapping;
    void *view;

    if (out == NULL || size == 0) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    ZeroMemory(out, sizeof(*out));

    mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, (LPSECURITY_ATTRIBUTES)sa, PAGE_READWRITE,
                                 (DWORD)(size >> 32), (DWORD)(size & 0xFFFFFFFFu), name);
    if (mapping == NULL) {
        ipc_sm_err(err_out, GetLastError());
        return FALSE;
    }
    view = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (view == NULL) {
        DWORD err = GetLastError();
        CloseHandle(mapping);
        ipc_sm_err(err_out, err);
        return FALSE;
    }
    out->mapping = mapping;
    out->view = view;
    out->map_size = size;
    ipc_sm_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_section_open(const wchar_t *name, DWORD desired_access, SIZE_T view_size,
                      ipc_section *out, DWORD *err_out)
{
    HANDLE mapping;
    void *view;

    if (out == NULL) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    ZeroMemory(out, sizeof(*out));

    mapping = OpenFileMappingW(desired_access, FALSE, name);
    if (mapping == NULL) {
        ipc_sm_err(err_out, GetLastError());
        return FALSE;
    }
    view = MapViewOfFile(mapping, desired_access, 0, 0, view_size);
    if (view == NULL) {
        DWORD err = GetLastError();
        CloseHandle(mapping);
        ipc_sm_err(err_out, err);
        return FALSE;
    }
    out->mapping = mapping;
    out->view = view;
    out->map_size = view_size;
    ipc_sm_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_section_map_view(HANDLE mapping, DWORD desired_access, DWORD offset_low,
                          SIZE_T view_size, void **view_out, DWORD *err_out)
{
    void *view;

    if (view_out == NULL || mapping == NULL) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *view_out = NULL;
    view = MapViewOfFile(mapping, desired_access, 0, offset_low, view_size);
    if (view == NULL) {
        ipc_sm_err(err_out, GetLastError());
        return FALSE;
    }
    *view_out = view;
    ipc_sm_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

void ipc_section_unmap(void *view)
{
    if (view != NULL) {
        UnmapViewOfFile(view);
    }
}

void ipc_section_close(ipc_section *section)
{
    if (section == NULL) {
        return;
    }
    if (section->view != NULL) {
        UnmapViewOfFile(section->view);
        section->view = NULL;
    }
    if (section->mapping != NULL) {
        CloseHandle(section->mapping);
        section->mapping = NULL;
    }
    section->map_size = 0;
}

BOOL ipc_current_user_sid_string(wchar_t *buf, size_t cap, DWORD *err_out)
{
    HANDLE token = NULL;
    BYTE *info = NULL;
    DWORD len = 0;
    LPWSTR sid_text = NULL;
    BOOL ok = FALSE;
    DWORD err = ERROR_SUCCESS;

    if (buf == NULL || cap == 0) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    buf[0] = L'\0';

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        err = GetLastError();
        goto cleanup;
    }
    GetTokenInformation(token, TokenUser, NULL, 0, &len);
    if (len == 0) {
        err = GetLastError();
        if (err == ERROR_SUCCESS) {
            err = ERROR_INVALID_DATA;
        }
        goto cleanup;
    }
    info = (BYTE *)HeapAlloc(GetProcessHeap(), 0, len);
    if (info == NULL) {
        err = ERROR_NOT_ENOUGH_MEMORY;
        goto cleanup;
    }
    if (!GetTokenInformation(token, TokenUser, info, len, &len)) {
        err = GetLastError();
        goto cleanup;
    }
    if (!ConvertSidToStringSidW(((TOKEN_USER *)info)->User.Sid, &sid_text)) {
        err = GetLastError();
        goto cleanup;
    }
    if (wcslen(sid_text) + 1 > cap) {
        err = ERROR_INSUFFICIENT_BUFFER;
        goto cleanup;
    }
    wcscpy(buf, sid_text);
    ok = TRUE;

cleanup:
    if (sid_text != NULL) {
        LocalFree(sid_text);
    }
    if (info != NULL) {
        HeapFree(GetProcessHeap(), 0, info);
    }
    if (token != NULL) {
        CloseHandle(token);
    }
    ipc_sm_err(err_out, ok ? ERROR_SUCCESS : err);
    return ok;
}

BOOL ipc_current_user_only_sddl(wchar_t *buf, size_t cap, DWORD *err_out)
{
    wchar_t sid[128];
    DWORD err = ERROR_SUCCESS;
    int n;

    if (buf == NULL || cap == 0) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    buf[0] = L'\0';
    if (!ipc_current_user_sid_string(sid, IPC_ARRAYSIZE(sid), &err)) {
        ipc_sm_err(err_out, err);
        return FALSE;
    }
    n = swprintf(buf, cap, L"D:P(A;;GA;;;%ls)", sid);
    if (n < 0 || (size_t)n >= cap) {
        buf[0] = L'\0';
        ipc_sm_err(err_out, ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    ipc_sm_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_make_sd_from_sddl(const wchar_t *sddl, PSECURITY_DESCRIPTOR *sd_out, DWORD *err_out)
{
    PSECURITY_DESCRIPTOR sd = NULL;

    if (sddl == NULL || sd_out == NULL) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *sd_out = NULL;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, NULL)) {
        ipc_sm_err(err_out, GetLastError());
        return FALSE;
    }
    *sd_out = sd;
    ipc_sm_err(err_out, ERROR_SUCCESS);
    return TRUE;
}

BOOL ipc_query_object_sddl(HANDLE obj, wchar_t *buf, size_t cap, DWORD *err_out)
{
    PSECURITY_DESCRIPTOR sd = NULL;
    LPWSTR text = NULL;
    DWORD rc;
    BOOL ok = FALSE;
    DWORD err = ERROR_SUCCESS;

    if (obj == NULL || buf == NULL || cap == 0) {
        ipc_sm_err(err_out, ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    buf[0] = L'\0';

    rc = GetSecurityInfo(obj, SE_KERNEL_OBJECT,
                         OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION |
                             DACL_SECURITY_INFORMATION,
                         NULL, NULL, NULL, NULL, &sd);
    if (rc != ERROR_SUCCESS) {
        err = rc;
        goto cleanup;
    }
    if (!ConvertSecurityDescriptorToStringSecurityDescriptorW(
            sd, SDDL_REVISION_1,
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
            &text, NULL)) {
        err = GetLastError();
        goto cleanup;
    }
    if (wcslen(text) + 1 > cap) {
        err = ERROR_INSUFFICIENT_BUFFER;
        goto cleanup;
    }
    wcscpy(buf, text);
    ok = TRUE;

cleanup:
    if (text != NULL) {
        LocalFree(text);
    }
    if (sd != NULL) {
        LocalFree(sd);
    }
    ipc_sm_err(err_out, ok ? ERROR_SUCCESS : err);
    return ok;
}
