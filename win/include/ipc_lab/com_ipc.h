#ifndef IPC_LAB_COM_IPC_H
#define IPC_LAB_COM_IPC_H

#include "ipc_lab/common.h"
#include "ipc_lab_com.h" /* MIDL-generated header (build/generated/com) */

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* Fixed test CLSID / IIDs (generated once, documented in RESULTS.md). */
#define CLSID_STR_IPC_LAB_COM "7a1b2c3d-4e5f-4a6b-8c7d-9e0f1a2b3c4d"
#define IID_STR_IPC_LAB_COM_FACTORY "8b2c3d4e-5f6a-4b7c-9d8e-0f1a2b3c4d5e"

/* HKCU registration helpers for the LocalServer + proxy/stub (test-only,
 * fully removed in cleanup). */
BOOL ipc_com_register_local_server(const wchar_t *exe_path, DWORD *err_out);
void ipc_com_unregister_local_server(void);
BOOL ipc_com_register_proxy_stub(const wchar_t *dll_path, DWORD *err_out);
void ipc_com_unregister_proxy_stub(void);

/* Server side (child process): registers the class object and pumps until
 * the stop event is signaled. */
BOOL ipc_com_server_run(const wchar_t *stop_event_name, DWORD *err_out);

/* Client side: CoCreateInstance via CLSCTX_LOCAL_SERVER and exercise the
 * interface; returns the IUnknown pointer (caller Release()s). */
IUnknown *ipc_com_client_create_and_exercise(DWORD *err_out);

#endif /* IPC_LAB_COM_IPC_H */
