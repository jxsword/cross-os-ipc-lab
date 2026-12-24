#ifndef IPC_LAB_PIDFD_H
#define IPC_LAB_PIDFD_H

#include <signal.h>
#include <sys/types.h>

int ipc_pidfd_open(pid_t pid, int flags);
int ipc_pidfd_send_signal(int pidfd, int sig, const siginfo_t *info,
                          unsigned int flags);
int ipc_pidfd_getfd(int pidfd, int target_fd, int flags);
int ipc_pidfd_wait_readable(int pidfd, int timeout_ms);

#endif
