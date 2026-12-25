#include "ipc_lab/probes.h"

#include "ipc_lab/common.h"
#include "ipc_lab/elevation.h"
#include "ipc_lab/error.h"

#include <shellapi.h>
#include <appmodel.h>

void ipc_probe_network_dde(ipc_probe_result *out)
{
    HMODULE h;

    if (out == NULL) {
        return;
    }
    out->name = "Network DDE (nddeapi.dll)";
    out->available = FALSE;
    out->error = ERROR_SUCCESS;
    h = LoadLibraryExW(L"nddeapi.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (h != NULL) {
        out->available = TRUE;
        snprintf(out->detail, sizeof(out->detail),
                 "nddeapi.dll present; Network DDE is deprecated/not implemented "
                 "by current Windows (calls return NDDE_NOT_IMPLEMENTED)");
        FreeLibrary(h);
    } else {
        snprintf(out->detail, sizeof(out->detail),
                 "nddeapi.dll not loadable: %lu", (unsigned long)GetLastError());
        out->error = GetLastError();
    }
}

void ipc_probe_remote_mailslot(ipc_probe_result *out)
{
    HANDLE h;

    if (out == NULL) {
        return;
    }
    out->name = "Remote Mailslots (\\localhost\\mailslot\\...)";
    out->available = FALSE;
    out->error = ERROR_SUCCESS;
    /* Remote mailslots are deprecated and disabled by default; SMB1 is not
     * enabled by this project. Opening the remote path must fail without
     * side effects. */
    SetLastError(0);
    h = CreateFileW(L"\\\\localhost\\mailslot\\IPCLabRemoteProbe", GENERIC_WRITE,
                    FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                    NULL);
    if (h != INVALID_HANDLE_VALUE) {
        out->available = TRUE;
        snprintf(out->detail, sizeof(out->detail),
                 "remote mailslot opened (unexpected on current Windows)");
        CloseHandle(h);
    } else {
        DWORD code = GetLastError();

        snprintf(out->detail, sizeof(out->detail),
                 "remote path rejected with %lu (%ls) as expected on Windows 11 "
                 "(Remote Mailslots deprecated/disabled)",
                 (unsigned long)code, ipc_format_win32(code));
        out->error = code;
    }
}

void ipc_probe_appcontainer(ipc_probe_result *out)
{
    LONG rc;
    UINT32 pkg_len;
    wchar_t pkg[128];
    DWORD pid = 0;

    if (out == NULL) {
        return;
    }
    out->name = "AppContainer / package identity";
    out->available = FALSE;
    out->error = ERROR_SUCCESS;
    pkg_len = (UINT32)(sizeof(pkg) / sizeof(wchar_t));
    rc = GetCurrentPackageFullName(&pkg_len, pkg);
    if (rc == APPMODEL_ERROR_NO_PACKAGE) {
        snprintf(out->detail, sizeof(out->detail),
                 "GetCurrentPackageFullName = APPMODEL_ERROR_NO_PACKAGE (15700): "
                 "no package identity; full UWP App Services out of scope");
        out->error = 15700;
    } else if (rc == ERROR_SUCCESS) {
        snprintf(out->detail, sizeof(out->detail),
                 "package identity present: %ls", pkg);
        out->available = TRUE;
    } else {
        snprintf(out->detail, sizeof(out->detail),
                 "GetCurrentPackageFullName = %ld", (long)rc);
        out->error = (DWORD)rc;
    }
    if (ProcessIdToSessionId(GetCurrentProcessId(), &pid)) {
        char extra[64];

        snprintf(extra, sizeof(extra), " session=%lu", (unsigned long)pid);
        strncat(out->detail, extra, sizeof(out->detail) - strlen(out->detail) - 1);
    }
}

void ipc_probe_msmq(ipc_probe_result *out)
{
    HMODULE h;

    if (out == NULL) {
        return;
    }
    out->name = "MSMQ (msmq.dll)";
    out->available = FALSE;
    out->error = ERROR_SUCCESS;
    h = LoadLibraryExW(L"msmq.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (h != NULL) {
        out->available = TRUE;
        snprintf(out->detail, sizeof(out->detail),
                 "msmq.dll present (optional component installed)");
        FreeLibrary(h);
    } else {
        snprintf(out->detail, sizeof(out->detail),
                 "msmq.dll not loadable: %lu (MSMQ optional component not "
                 "installed)", (unsigned long)GetLastError());
        out->error = GetLastError();
    }
}

void ipc_probe_token_session(ipc_probe_result *out)
{
    ipc_token_info info;
    DWORD session = 0;
    char extra[160];

    if (out == NULL) {
        return;
    }
    out->name = "Token / session info";
    out->available = FALSE;
    out->error = ERROR_SUCCESS;
    if (!ipc_query_token_info(&info)) {
        snprintf(out->detail, sizeof(out->detail), "token query failed");
        out->error = GetLastError();
        return;
    }
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) {
        session = 0;
    }
    snprintf(out->detail, sizeof(out->detail),
             "elevated=%d elevation_type=%lu session=%lu privileges=%lu "
             "SeCreateGlobal=%d/%d SeImpersonate=%d/%d",
             info.elevated ? 1 : 0, (unsigned long)info.elevation_type,
             (unsigned long)session, (unsigned long)info.privilege_count,
             info.has_create_global ? 1 : 0, info.enabled_create_global ? 1 : 0,
             info.has_impersonate ? 1 : 0, info.enabled_impersonate ? 1 : 0);
    out->available = TRUE;
}
