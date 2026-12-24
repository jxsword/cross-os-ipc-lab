#ifndef IPC_LAB_PROBES_H
#define IPC_LAB_PROBES_H

/* Each probe returns 0 on success or -1 with errno set (and logs key errno). */
int ipc_probe_memfd(int *out_fd);
int ipc_probe_pidfd(int *out_fd);
int ipc_probe_io_uring(void);
int ipc_probe_unshare_ipc_ns(void);
int ipc_probe_posix_mq(const char *name);
int ipc_probe_headers(void);
void ipc_probe_env_summary(void);

#endif
