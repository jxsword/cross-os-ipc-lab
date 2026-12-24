#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/signals.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/signalfd.h>
#include <unistd.h>

static int child_sender(pid_t parent)
{
    if (ipc_sig_send(parent, SIGUSR1) != 0) return 10;
    if (ipc_sig_send(parent, SIGUSR1) != 0) return 11;
    if (ipc_sigqueue_send(parent, SIGRTMIN, 11) != 0) return 12;
    ipc_lab_sleep_ms(10);
    if (ipc_sigqueue_send(parent, SIGRTMIN, 22) != 0) return 13;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "sender") == 0) {
        pid_t parent;
        ipc_lab_parse_int(argv[3], (int *)&parent);
        return child_sender(parent);
    }

    ipc_test_begin("M08 signal / sigqueue / signalfd");
    sigset_t mask, cur, oldset;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigaddset(&mask, SIGRTMIN);
    sigaddset(&mask, SIGKILL); /* must be silently ignored by pthread_sigmask */
    sigaddset(&mask, SIGSTOP);
    IPC_ASSERT(ipc_sig_block(&mask, &oldset) == 0);
    IPC_ASSERT(pthread_sigmask(SIG_BLOCK, NULL, &cur) == 0);
    IPC_ASSERT(sigismember(&cur, SIGKILL) == 0 && sigismember(&cur, SIGSTOP) == 0);

    int sfd = ipc_signalfd_create(&mask, SFD_NONBLOCK);
    if (sfd < 0) {
        IPC_SKIP("signalfd 不可用: %s", ipc_last_error_string());
    }
    char pidstr[32];
    snprintf(pidstr, sizeof(pidstr), "%ld", (long)getpid());
    const char *args[] = { pidstr, NULL };
    pid_t pid = ipc_harness_spawn("sender", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);

    int standard = 0, rt11 = 0, rt22 = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 3000;
    while ((rt11 == 0 || rt22 == 0 || standard == 0) && ipc_lab_now_ms() < deadline) {
        struct pollfd pfd = { .fd = sfd, .events = POLLIN };
        int r = poll(&pfd, 1, 200);
        if (r <= 0) {
            continue;
        }
        struct signalfd_siginfo si;
        ssize_t n = read(sfd, &si, sizeof(si));
        if (n != (ssize_t)sizeof(si)) {
            break;
        }
        if (si.ssi_signo == SIGUSR1) {
            standard++;
        } else if ((int)si.ssi_signo == SIGRTMIN) {
            if (si.ssi_int == 11) rt11++;
            if (si.ssi_int == 22) rt22++;
        }
    }
    IPC_ASSERT(standard >= 1 && standard <= 2);
    ipc_test_note("标准信号 SIGUSR1 收到 %d 次（不排队，可能合并）", standard);
    IPC_ASSERT(rt11 == 1 && rt22 == 1);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    close(sfd);
    IPC_ASSERT(pthread_sigmask(SIG_SETMASK, &oldset, NULL) == 0);
    return ipc_test_end();

cleanup:
    if (sfd >= 0) close(sfd);
    (void)pthread_sigmask(SIG_SETMASK, &oldset, NULL);
    return ipc_test_end();
}
