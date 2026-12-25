#ifndef IPC_LAB_PROBES_H
#define IPC_LAB_PROBES_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M15 legacy / capability probes: read-only, never fail the suite. */

typedef struct ipc_probe_result {
    const char *name;
    BOOL available;
    DWORD error; /* 0 when available */
    char detail[192];
} ipc_probe_result;

void ipc_probe_network_dde(ipc_probe_result *out);
void ipc_probe_remote_mailslot(ipc_probe_result *out);
void ipc_probe_appcontainer(ipc_probe_result *out);
void ipc_probe_msmq(ipc_probe_result *out);
void ipc_probe_token_session(ipc_probe_result *out);

#endif /* IPC_LAB_PROBES_H */
