#ifndef IPC_LAB_SIGNALS_H
#define IPC_LAB_SIGNALS_H

#include <signal.h>

int ipc_sig_block(const sigset_t *set, sigset_t *oldset);
int ipc_sig_send(pid_t pid, int sig);
int ipc_sigqueue_send(pid_t pid, int sig, int value);
int ipc_signalfd_create(const sigset_t *mask, int flags);

#endif
