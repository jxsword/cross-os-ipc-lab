/* COM client side (M14): HKCU registration of the LocalServer + proxy/stub,
 * CoCreateInstance(CLSCTX_LOCAL_SERVER), exercise the interface, cleanup. */
#include "ipc_lab/com_ipc.h"

#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#include <ole2.h>

/* CLSID_IPC_LabCom is defined in com_guids.c (MIDL's coclass CLSID
 * emission is build-order dependent, so we define it ourselves).
 * PS_CLSID is a dedicated proxy/stub CLSID so the class CLSID only
 * carries LocalServer32. */
extern const CLSID CLSID_IPC_LabCom;

static const CLSID PS_CLSID = {
    0xd5e6f7a8, 0x1b2c, 0x4d3e, { 0x9f, 0x0a, 0x1b, 0x2c, 0x3d, 0x4e, 0x5f, 0x60 }
};

static void ipc_com_set_value(HKEY root, const wchar_t *subkey, const wchar_t *name,
                              const wchar_t *value)
{
    HKEY hkey = NULL;
    LONG rc;

    rc = RegCreateKeyExW(root, subkey, 0, NULL, 0, KEY_SET_VALUE, NULL,
                        &hkey, NULL);
    if (rc != ERROR_SUCCESS) {
        ipc_out("com: RegCreateKeyExW(%ls) failed: %ld (%ls)\n",
                subkey, (long)rc, ipc_format_win32((DWORD)rc));
        return;
    }
    rc = RegSetValueExW(hkey, name, 0, REG_SZ, (const BYTE *)value,
                        (DWORD)((wcslen(value) + 1) * sizeof(wchar_t)));
    if (rc != ERROR_SUCCESS) {
        ipc_out("com: RegSetValueExW(%ls) failed: %ld (%ls)\n",
                name ? name : L"(default)", (long)rc, ipc_format_win32((DWORD)rc));
    }
    RegCloseKey(hkey);
}

static void ipc_com_format_guid(const GUID *g, wchar_t *buf, size_t cap)
{
    swprintf(buf, cap, L"{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
             (unsigned long)g->Data1, (unsigned)g->Data2, (unsigned)g->Data3,
             g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3],
             g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}

BOOL ipc_com_register_local_server(const wchar_t *server_cmdline, DWORD *err_out)
{
    wchar_t clsid[64];
    wchar_t subkey[256];

    ipc_com_format_guid(&CLSID_IPC_LabCom, clsid, IPC_ARRAYSIZE(clsid));
    swprintf(subkey, IPC_ARRAYSIZE(subkey),
             L"Software\\Classes\\CLSID\\%ls\\LocalServer32", clsid);
    ipc_com_set_value(HKEY_CURRENT_USER, subkey, NULL, server_cmdline);
    ipc_out("com: registering LocalServer32 under HKCU\\Software\\Classes\\CLSID\\%ls\n",
            clsid);
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

void ipc_com_unregister_local_server(void)
{
    wchar_t clsid[64];
    wchar_t subkey[256];

    ipc_com_format_guid(&CLSID_IPC_LabCom, clsid, IPC_ARRAYSIZE(clsid));
    swprintf(subkey, IPC_ARRAYSIZE(subkey),
             L"Software\\Classes\\CLSID\\%ls", clsid);
    RegDeleteTreeW(HKEY_CURRENT_USER, subkey);
}

BOOL ipc_com_register_proxy_stub(const wchar_t *dll_path, DWORD *err_out)
{
    wchar_t iid[64];
    wchar_t psclsid[64];
    wchar_t subkey[512];
    wchar_t value[64];

    ipc_com_format_guid(&IID_IIPCLabCom, iid, IPC_ARRAYSIZE(iid));
    ipc_com_format_guid(&PS_CLSID, psclsid, IPC_ARRAYSIZE(psclsid));
    swprintf(subkey, IPC_ARRAYSIZE(subkey),
             L"Software\\Classes\\Interface\\%ls\\ProxyStubClsid32", iid);
    swprintf(value, IPC_ARRAYSIZE(value), L"%ls", psclsid);
    ipc_com_set_value(HKEY_CURRENT_USER, subkey, NULL, value);
    swprintf(subkey, IPC_ARRAYSIZE(subkey),
             L"Software\\Classes\\CLSID\\%ls\\InprocServer32", psclsid);
    ipc_com_set_value(HKEY_CURRENT_USER, subkey, NULL, dll_path);
    ipc_out("com: registered proxy/stub for IID %ls -> PS %ls\n", iid,
            psclsid);
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

void ipc_com_unregister_proxy_stub(void)
{
    wchar_t iid[64];
    wchar_t psclsid[64];
    wchar_t subkey[512];

    ipc_com_format_guid(&IID_IIPCLabCom, iid, IPC_ARRAYSIZE(iid));
    ipc_com_format_guid(&PS_CLSID, psclsid, IPC_ARRAYSIZE(psclsid));
    swprintf(subkey, IPC_ARRAYSIZE(subkey),
             L"Software\\Classes\\Interface\\%ls", iid);
    RegDeleteTreeW(HKEY_CURRENT_USER, subkey);
    swprintf(subkey, IPC_ARRAYSIZE(subkey),
             L"Software\\Classes\\CLSID\\%ls", psclsid);
    RegDeleteTreeW(HKEY_CURRENT_USER, subkey);
}

IUnknown *ipc_com_client_create_and_exercise(DWORD *err_out)
{
    IUnknown *unk = NULL;
    IIPCLabCom *com = NULL;
    HRESULT hr;
    long result = 0;
    wchar_t *echo = NULL;

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        ipc_out("com: CoInitializeEx failed: 0x%08lX (%ls)\n",
                (unsigned long)hr, ipc_format_hresult(hr));
        *err_out = (DWORD)hr;
        return NULL;
    }
    hr = CoCreateInstance(&CLSID_IPC_LabCom, NULL, CLSCTX_SERVER,
                         &IID_IIPCLabCom, (void **)&com);
    if (FAILED(hr)) {
        ipc_out("com: CoCreateInstance failed: 0x%08lX (%ls)\n",
                (unsigned long)hr, ipc_format_hresult(hr));
        *err_out = (DWORD)hr;
        CoUninitialize();
        return NULL;
    }
    hr = com->lpVtbl->Add(com, 19, 23, &result);
    if (FAILED(hr) || result != 42) {
        ipc_out("com: Add failed hr=0x%08lX result=%ld\n",
                (unsigned long)hr, (long)result);
        com->lpVtbl->Release(com);
        *err_out = (DWORD)hr;
        return NULL;
    }
    hr = com->lpVtbl->Echo(com, L"中文-COM-Echo", &echo);
    if (FAILED(hr) || echo == NULL || wcscmp(echo, L"中文-COM-Echo") != 0) {
        ipc_out("com: Echo failed hr=0x%08lX\n", (unsigned long)hr);
        if (echo != NULL) {
            CoTaskMemFree(echo);
        }
        com->lpVtbl->Release(com);
        *err_out = (DWORD)hr;
        return NULL;
    }
    CoTaskMemFree(echo);
    com->lpVtbl->Shutdown(com);
    unk = (IUnknown *)com;
    CoUninitialize();
    *err_out = ERROR_SUCCESS;
    return unk;
}
