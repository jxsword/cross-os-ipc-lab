#ifndef IPC_LAB_ERROR_H
#define IPC_LAB_ERROR_H

const char *ipc_format_errno(int err);
const char *ipc_last_error_string(void);
void ipc_log(const char *role, const char *fmt, ...);

#endif
