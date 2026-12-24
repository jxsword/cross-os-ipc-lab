#include "ipc_lab/dde_ipc.h"

#include "ipc_lab/error.h"

static DWORD g_dde_instance = 0;
static BOOL g_dde_inited = FALSE;
static HSZ g_dde_service = NULL;
static HSZ g_dde_topic = NULL;
static HSZ g_dde_item = NULL;

static BYTE g_dde_payload[] = {
    0x2D, 0x4E, /* 中 U+4E2D */
    0x87, 0x65, /* 文 U+6587 */
    0x2D, 0x00, /* - */
    0x44, 0x00, /* D */
    0x44, 0x00, /* D */
    0x45, 0x00, /* E */
    0x2D, 0x00, /* - */
    0xCD, 0x54, /* 响 U+54CD */
    0x94, 0x5E, /* 应 U+5E94 */
    0x00, 0x00  /* terminator */
};
static DWORD g_dde_payload_len = 20;

static LRESULT CALLBACK ipc_dde_callback(UINT uType, UINT uFmt, HCONV hconv,
                                        HSZ hsz1, HSZ hsz2, HDDEDATA hdd,
                                        DWORD_PTR dwData1, DWORD_PTR dwData2)
{
    IPC_UNUSED(uFmt);
    IPC_UNUSED(hconv);
    IPC_UNUSED(hsz2);
    IPC_UNUSED(hdd);
    IPC_UNUSED(dwData1);
    IPC_UNUSED(dwData2);
    if (uType == XTYP_CONNECT) {
        /* Accept the incoming connection (returning 0 would reject it). */
        return TRUE;
    }
    if (uType == XTYP_REQUEST && g_dde_service != NULL) {
        return (LRESULT)DdeCreateDataHandle(g_dde_instance, g_dde_payload,
                                           g_dde_payload_len, 0, g_dde_item,
                                           CF_UNICODETEXT, 0);
    }
    return 0;
}

BOOL ipc_dde_initialize(DWORD *err_out)
{
    if (g_dde_inited) {
        if (err_out != NULL) {
            *err_out = ERROR_SUCCESS;
        }
        return TRUE;
    }
    g_dde_payload_len = 20;
    if (!DdeInitializeW(&g_dde_instance, ipc_dde_callback,
                        APPCLASS_STANDARD | MF_CALLBACKS | MF_HSZ_INFO |
                            MF_LINKS,
                        0)) {
        g_dde_inited = TRUE;
        if (err_out != NULL) {
            *err_out = ERROR_SUCCESS;
        }
        return TRUE;
    }
    if (err_out != NULL) {
        *err_out = GetLastError();
    }
    return FALSE;
}

/* Server side: create string handles, register the service name. */
BOOL ipc_dde_server_init(const wchar_t *service, const wchar_t *topic,
                         const wchar_t *item, DWORD *err_out)
{
    if (!ipc_dde_initialize(err_out)) {
        return FALSE;
    }
    g_dde_service = DdeCreateStringHandleW(g_dde_instance, service,
                                          CP_WINUNICODE);
    g_dde_topic = DdeCreateStringHandleW(g_dde_instance, topic, CP_WINUNICODE);
    g_dde_item = DdeCreateStringHandleW(g_dde_instance, item, CP_WINUNICODE);
    if (g_dde_service == NULL || g_dde_topic == NULL || g_dde_item == NULL) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    DdeNameService(g_dde_instance, g_dde_service, NULL, DNS_REGISTER);
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

void ipc_dde_terminate(void)
{
    if (g_dde_inited) {
        DdeNameService(g_dde_instance, g_dde_service, NULL, DNS_UNREGISTER);
    }
    if (g_dde_service != NULL) {
        DdeFreeStringHandle(g_dde_instance, g_dde_service);
        g_dde_service = NULL;
    }
    if (g_dde_topic != NULL) {
        DdeFreeStringHandle(g_dde_instance, g_dde_topic);
        g_dde_topic = NULL;
    }
    if (g_dde_item != NULL) {
        DdeFreeStringHandle(g_dde_instance, g_dde_item);
        g_dde_item = NULL;
    }
    if (g_dde_inited) {
        DdeUninitialize(g_dde_instance);
        g_dde_inited = FALSE;
        g_dde_instance = 0;
    }
}

HDDEDATA ipc_dde_client_request(const wchar_t *service, const wchar_t *topic,
                                const wchar_t *item, DWORD *err_out)
{
    HSZ hsz_service = NULL;
    HSZ hsz_topic = NULL;
    HSZ hsz_item = NULL;
    HCONV hconv = NULL;
    HDDEDATA hdata = NULL;
    int attempt = 0;

    if (!ipc_dde_initialize(err_out)) {
        *err_out = 1001;
        return NULL;
    }
    hdata = NULL;
    for (attempt = 0; attempt < 5 && hdata == NULL; attempt++) {
        hsz_service = DdeCreateStringHandleW(g_dde_instance, service,
                                            CP_WINUNICODE);
        hsz_topic = DdeCreateStringHandleW(g_dde_instance, topic, CP_WINUNICODE);
        hsz_item = DdeCreateStringHandleW(g_dde_instance, item, CP_WINUNICODE);
        if (hsz_service == NULL || hsz_topic == NULL || hsz_item == NULL) {
            *err_out = 1002;
            goto cleanup;
        }
        hconv = DdeConnect(g_dde_instance, hsz_service, hsz_topic, 0);
        if (hconv == NULL) {
            DdeFreeStringHandle(g_dde_instance, hsz_item);
            DdeFreeStringHandle(g_dde_instance, hsz_topic);
            DdeFreeStringHandle(g_dde_instance, hsz_service);
            hsz_item = NULL;
            hsz_topic = NULL;
            hsz_service = NULL;
            if (attempt + 1 < 5) {
                Sleep(400); /* service registration may still be propagating */
            }
            continue;
        }
        hdata = DdeClientTransaction(NULL, 0, hconv, hsz_item, CF_UNICODETEXT,
                                     XTYP_REQUEST, 10000, NULL);
        if (hdata == NULL) {
            *err_out = 1004;
        }
        break;
    }
    if (hdata != NULL) {
        *err_out = ERROR_SUCCESS;
    }

cleanup:
    if (hconv != NULL) {
        DdeDisconnect(hconv);
    }
    if (hsz_item != NULL) {
        DdeFreeStringHandle(g_dde_instance, hsz_item);
    }
    if (hsz_topic != NULL) {
        DdeFreeStringHandle(g_dde_instance, hsz_topic);
    }
    if (hsz_service != NULL) {
        DdeFreeStringHandle(g_dde_instance, hsz_service);
    }
    return hdata;
}
