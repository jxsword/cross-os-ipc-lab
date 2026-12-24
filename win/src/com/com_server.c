/* COM LocalServer side (M14): implements IIPCLabCom + IClassFactory,
 * registers the class object and runs until the stop event. */
#include "ipc_lab/com_ipc.h"

#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#include <ole2.h>

/* CLSID_IPC_LabCom is defined in com_guids.c. */
extern const CLSID CLSID_IPC_LabCom;

typedef struct ipc_com_object {
    IIPCLabCom self;
    LONG refs;
} ipc_com_object;

typedef struct ipc_com_factory {
    IIPCLabComFactory self;
    LONG refs;
} ipc_com_factory;

static HRESULT WINAPI ipc_com_qi(IIPCLabCom *self, REFIID iid, void **out);
static ULONG WINAPI ipc_com_addref(IIPCLabCom *self);
static ULONG WINAPI ipc_com_release(IIPCLabCom *self);
static HRESULT WINAPI ipc_com_add(IIPCLabCom *self, long a, long b, long *result);
static HRESULT WINAPI ipc_com_echo(IIPCLabCom *self, const wchar_t *text,
                                    wchar_t **out_text);
static HRESULT WINAPI ipc_com_shutdown(IIPCLabCom *self);

static const IIPCLabComVtbl g_com_vtable = {
    ipc_com_qi,
    ipc_com_addref,
    ipc_com_release,
    ipc_com_add,
    ipc_com_echo,
    ipc_com_shutdown,
};

static HRESULT WINAPI factory_qi(IIPCLabComFactory *self, REFIID iid, void **out);
static ULONG WINAPI factory_addref(IIPCLabComFactory *self);
static ULONG WINAPI factory_release(IIPCLabComFactory *self);
static HRESULT WINAPI factory_create(IIPCLabComFactory *self, IUnknown *outer,
                                     const IID *const iid, IUnknown **out);

static const IIPCLabComFactoryVtbl g_factory_vtable = {
    factory_qi,
    factory_addref,
    factory_release,
    factory_create,
};

static ipc_com_object *ipc_com_object_create(void)
{
    ipc_com_object *obj = (ipc_com_object *)HeapAlloc(GetProcessHeap(), 0,
                                                     sizeof(ipc_com_object));

    if (obj != NULL) {
        ZeroMemory(obj, sizeof(*obj));
        obj->self.lpVtbl = &g_com_vtable;
        obj->refs = 1;
    }
    return obj;
}

/* --- IIPCLabCom --------------------------------------------------------- */

static HRESULT WINAPI ipc_com_qi(IIPCLabCom *self, REFIID iid, void **out)
{
    ipc_com_object *obj = (ipc_com_object *)self;

    if (out == NULL) {
        return E_POINTER;
    }
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IIPCLabCom)) {
        *out = self;
    } else {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&obj->refs);
    return S_OK;
}

static ULONG WINAPI ipc_com_addref(IIPCLabCom *self)
{
    ipc_com_object *obj = (ipc_com_object *)self;

    return InterlockedIncrement(&obj->refs);
}

static ULONG WINAPI ipc_com_release(IIPCLabCom *self)
{
    ipc_com_object *obj = (ipc_com_object *)self;
    ULONG refs = InterlockedDecrement(&obj->refs);

    if (refs == 0) {
        HeapFree(GetProcessHeap(), 0, obj);
    }
    return refs;
}

static HRESULT WINAPI ipc_com_add(IIPCLabCom *self, long a, long b, long *result)
{
    if (result == NULL) {
        return E_POINTER;
    }
    *result = a + b;
    return S_OK;
}

static HRESULT WINAPI ipc_com_echo(IIPCLabCom *self, const wchar_t *text,
                                    wchar_t **out_text)
{
    size_t len = 0;

    IPC_UNUSED(self);
    if (out_text == NULL || text == NULL) {
        return E_POINTER;
    }
    while (text[len] != L'\0') {
        len++;
    }
    len++;
    *out_text = (wchar_t *)CoTaskMemAlloc(len * sizeof(wchar_t));
    if (*out_text == NULL) {
        return E_OUTOFMEMORY;
    }
    memcpy(*out_text, text, len * sizeof(wchar_t));
    return S_OK;
}

static HRESULT WINAPI ipc_com_shutdown(IIPCLabCom *self)
{
    IPC_UNUSED(self);
    return S_OK;
}

/* --- IClassFactory ------------------------------------------------------ */

static HRESULT WINAPI factory_qi(IIPCLabComFactory *self, REFIID iid, void **out)
{
    ipc_com_factory *f = (ipc_com_factory *)self;

    if (out == NULL) {
        return E_POINTER;
    }
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IClassFactory) ||
        IsEqualIID(iid, &IID_IIPCLabComFactory)) {
        *out = self;
    } else {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&f->refs);
    return S_OK;
}

static ULONG WINAPI factory_addref(IIPCLabComFactory *self)
{
    ipc_com_factory *f = (ipc_com_factory *)self;

    return InterlockedIncrement(&f->refs);
}

static ULONG WINAPI factory_release(IIPCLabComFactory *self)
{
    ipc_com_factory *f = (ipc_com_factory *)self;
    ULONG refs = InterlockedDecrement(&f->refs);

    if (refs == 0) {
        HeapFree(GetProcessHeap(), 0, f);
    }
    return refs;
}

static HRESULT WINAPI factory_create(IIPCLabComFactory *self, IUnknown *outer,
                                     const IID *const iid, IUnknown **out)
{
    ipc_com_object *obj;

    IPC_UNUSED(self);
    if (out == NULL || outer != NULL) {
        return E_POINTER;
    }
    obj = ipc_com_object_create();
    if (obj == NULL) {
        return E_OUTOFMEMORY;
    }
    return (HRESULT)obj->self.lpVtbl->QueryInterface(&obj->self, iid,
                                                     (void **)out);
}

BOOL ipc_com_server_run(const wchar_t *stop_event_name, DWORD *err_out)
{
    ipc_com_factory *factory;
    HANDLE stop_event;
    DWORD reg = 0;
    HRESULT hr;
    BOOL ok = FALSE;

    hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        ipc_out("com server: CoInitializeEx failed: 0x%08lX (%ls)\n",
                (unsigned long)hr, ipc_format_hresult(hr));
        *err_out = (DWORD)hr;
        return FALSE;
    }
    factory = (ipc_com_factory *)HeapAlloc(GetProcessHeap(), 0,
                                           sizeof(ipc_com_factory));
    if (factory == NULL) {
        *err_out = ERROR_NOT_ENOUGH_MEMORY;
        return FALSE;
    }
    ZeroMemory(factory, sizeof(*factory));
    factory->self.lpVtbl = &g_factory_vtable;
    factory->refs = 1;

    stop_event = OpenEventW(EVENT_MODIFY_STATE, FALSE, stop_event_name);
    if (stop_event == NULL) {
        stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    }

    hr = CoRegisterClassObject(&CLSID_IPC_LabCom, (IUnknown *)factory,
                               CLSCTX_SERVER, REGCLS_MULTIPLEUSE, &reg);
    if (FAILED(hr)) {
        ipc_out("com server: CoRegisterClassObject failed: 0x%08lX (%ls)\n",
                (unsigned long)hr, ipc_format_hresult(hr));
        *err_out = (DWORD)hr;
        goto cleanup;
    }
    ipc_out("com server: class object registered, waiting for stop\n");
    {
        DWORD w = WaitForSingleObject(stop_event, 15000);

        if (w == WAIT_OBJECT_0) {
            ok = TRUE;
        }
    }

cleanup:
    if (ok) {
        CoRevokeClassObject(reg);
    }
    if (stop_event != NULL) {
        CloseHandle(stop_event);
    }
    factory->self.lpVtbl->Release(&factory->self);
    CoUninitialize();
    *err_out = ok ? ERROR_SUCCESS : (DWORD)hr;
    return ok;
}
