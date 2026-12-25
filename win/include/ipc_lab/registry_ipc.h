#ifndef IPC_LAB_REGISTRY_IPC_H
#define IPC_LAB_REGISTRY_IPC_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M12 registry exchange: HKCU sandbox + RegNotifyChangeKeyValue. */
BOOL ipc_reg_make_sandbox(wchar_t *key_name, size_t cap, DWORD *err_out);
BOOL ipc_reg_delete_sandbox(const wchar_t *key_name, DWORD *err_out);
BOOL ipc_reg_set_dword(const wchar_t *key_name, DWORD value, DWORD *err_out);
BOOL ipc_reg_get_dword(const wchar_t *key_name, DWORD *value_out,
                       DWORD *err_out);

/* Reader side: waits for a value change under HKCU\Software\IPCLab\<key>. */
BOOL ipc_reg_wait_change(const wchar_t *key_name, DWORD timeout_ms,
                         DWORD *err_out);

#endif /* IPC_LAB_REGISTRY_IPC_H */
