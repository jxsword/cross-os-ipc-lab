#ifndef IPC_LAB_ERROR_H
#define IPC_LAB_ERROR_H

#include <stddef.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* Each function returns a pointer to a ring-buffer string valid until overwritten. */
const char *ipc_format_errno(int err);
const char *ipc_format_last_errno(void);

#endif /* IPC_LAB_ERROR_H */
