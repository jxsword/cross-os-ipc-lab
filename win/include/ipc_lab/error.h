#ifndef IPC_LAB_ERROR_H
#define IPC_LAB_ERROR_H

#include <windows.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* Each function returns a pointer to a ring-buffer string valid until overwritten. */
const wchar_t *ipc_format_win32(DWORD err);
const wchar_t *ipc_format_wsa(int err);
const wchar_t *ipc_format_hresult(HRESULT hr);
const wchar_t *ipc_format_rpc(unsigned err);
const wchar_t *ipc_format_last_error(void);

#endif /* IPC_LAB_ERROR_H */
