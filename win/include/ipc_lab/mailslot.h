#ifndef IPC_LAB_MAILSLOT_H
#define IPC_LAB_MAILSLOT_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M05 local mailslots: a pseudofile (\\.\mailslot\<name>) with a single writer
 * per message read model. */
BOOL ipc_mailslot_create_server(const wchar_t *name, DWORD max_message_size,
                                DWORD read_timeout_ms, HANDLE *out, DWORD *err_out);

BOOL ipc_mailslot_get_info(HANDLE slot, DWORD *msg_count, DWORD *next_size,
                           DWORD *max_size, DWORD *timeout_ms, DWORD *err_out);

/* Client side: open \\.\mailslot\<name> for writing and send one message. */
BOOL ipc_mailslot_client_write(const wchar_t *name, const void *buf, DWORD len,
                               DWORD timeout_ms, DWORD *err_out);

/* Server side blocking read with timeout. */
BOOL ipc_mailslot_server_read(HANDLE slot, void *buf, DWORD buf_len,
                              DWORD timeout_ms, DWORD *bytes_read, DWORD *err_out);

#endif /* IPC_LAB_MAILSLOT_H */
