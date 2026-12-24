#include "ipc_lab/signals.h"

#include <errno.h>
#include <sys/signalfd.h>
#include <unistd.h>

int ipc_sig_block(const sigset_t *set, sigset_t *oldset)
{
    return pthread_sigmask(SIG_BLOCK, set, oldset);
}

int ipc_sig_send(pid_t pid, int sig)
{
    return kill(pid, sig);
}

int ipc_sigqueue_send(pid_t pid, int sig, int value)
{
    union sigval sv;
    sv.sival_int = value;
    return sigqueue(pid, sig, sv);
}

int ipc_signalfd_create(const sigset_t *mask, int flags)
{
    return signalfd(-1, mask, flags | SFD_CLOEXEC);
}
