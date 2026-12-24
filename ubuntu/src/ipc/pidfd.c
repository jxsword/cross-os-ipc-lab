#include "ipc_lab/pidfd.h"

#include <errno.h>
#include <poll.h>
#include <sys/syscall.h>
#include <unistd.h>

int ipc_pidfd_open(pid_t pid, int flags)
{
    return (int)syscall(SYS_pidfd_open, pid, flags);
}

int ipc_pidfd_send_signal(int pidfd, int sig, const siginfo_t *info,
                          unsigned int flags)
{
    return (int)syscall(SYS_pidfd_send_signal, pidfd, sig, info, flags);
}

int ipc_pidfd_getfd(int pidfd, int target_fd, int flags)
{
    return (int)syscall(SYS_pidfd_getfd, pidfd, target_fd, flags);
}

int ipc_pidfd_wait_readable(int pidfd, int timeout_ms)
{
    struct pollfd pfd = { .fd = pidfd, .events = POLLIN };
    int r;
    do {
        r = poll(&pfd, 1, timeout_ms);
    } while (r < 0 && errno == EINTR);
    return r;
}
