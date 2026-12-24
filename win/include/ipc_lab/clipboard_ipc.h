#ifndef IPC_LAB_CLIPBOARD_IPC_H
#define IPC_LAB_CLIPBOARD_IPC_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M09 clipboard: private format read/write. Callers must ensure
 * IPC_LAB_ALLOW_CLIPBOARD=1 and an interactive desktop before use; this
 * module WIPEES the user's clipboard. */
UINT ipc_clipboard_register_format(const wchar_t *name);
BOOL ipc_clipboard_set(const wchar_t *format_name, const void *data,
                       DWORD len, DWORD *err_out);
BOOL ipc_clipboard_get(UINT format, void *buf, DWORD buf_len, DWORD *len_out,
                       DWORD *err_out);
BOOL ipc_clipboard_clear(void);

#endif /* IPC_LAB_CLIPBOARD_IPC_H */
