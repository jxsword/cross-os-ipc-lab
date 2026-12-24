#ifndef IPC_LAB_DDE_IPC_H
#define IPC_LAB_DDE_IPC_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#include <ddeml.h>

/* M10 DDEML minimal conversation across two processes. */

typedef LRESULT(CALLBACK *ipc_dde_callback_fn)(UINT uType, UINT uFmt,
                                               HCONV hconv, HSZ hsz1,
                                               HSZ hsz2, HDDEDATA hdd,
                                               DWORD_PTR dwData1,
                                               DWORD_PTR dwData2);

BOOL ipc_dde_initialize(DWORD *err_out);
void ipc_dde_terminate(void);

/* Server side: creates the service name and item, returns conversation. */
BOOL ipc_dde_server_init(const wchar_t *service, const wchar_t *topic,
                         const wchar_t *item, DWORD *err_out);

/* Client side: connects to service/topic and requests item; returns the
 * string payload (caller frees with DdeFreeDataHandle). */
HDDEDATA ipc_dde_client_request(const wchar_t *service, const wchar_t *topic,
                                const wchar_t *item, DWORD *err_out);

#endif /* IPC_LAB_DDE_IPC_H */
