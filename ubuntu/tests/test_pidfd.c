#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/pidfd.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef PIDFD_NONBLOCK
#define PIDFD_NONBLOCK O_NONBLOCK
#endif

/* Child reports its memfd number, then waits for a go byte on ctrl_r and exits. */
static int child_target(int ctrl_r, int report_w)
{
    int fd = (int)syscall(SYS_memfd_create, "ipc_lab_pidfd", MFD_CLOEXEC);
    if (fd < 0) return 11;
    char num[16];
    int n = snprintf(num, sizeof(num), "%d", fd);
    if (write(report_w, num, (size_t)n) != n) return 12;
    char go = 0;
    if (read(ctrl_r, &go, 1) != 1 || go != 'g') {
        return 10;
    }
    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 5 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "target") == 0) {
        int ctrl_r, report_w;
        ipc_lab_parse_int(argv[3], &ctrl_r);
        ipc_lab_parse_int(argv[4], &report_w);
        return child_target(ctrl_r, report_w);
    }

    ipc_test_begin("M12 pidfd lifecycle / signal / getfd");
    int probe_fd = -1;
    if (ipc_probe_pidfd(&probe_fd) != 0) {
        IPC_SKIP("pidfd_open 不可用: %s", ipc_last_error_string());
    }
    close(probe_fd);
    probe_fd = -1;

    int ctrl[2] = { -1, -1 };
    int rep[2] = { -1, -1 };
    static int pidfd = -1; /* static storage avoids GCC -O3 maybe-uninitialized false positive on goto cleanup */
    IPC_ASSERT(pipe2(ctrl, O_CLOEXEC) == 0);
    IPC_ASSERT(pipe2(rep, O_CLOEXEC) == 0);
    char ctrl_r[16], rep_w[16];
    snprintf(ctrl_r, sizeof(ctrl_r), "%d", ctrl[0]);
    snprintf(rep_w, sizeof(rep_w), "%d", rep[1]);
    /* Both ends must survive exec; harness clears CLOEXEC on inherit_fd. */
    IPC_ASSERT(fcntl(rep[1], F_SETFD, 0) == 0);
    const char *args[] = { ctrl_r, rep_w, NULL };
    pid_t pid = ipc_harness_spawn("target", args, ctrl[0], IPC_LAB_TIMEOUT_MS);
    pidfd = ipc_pidfd_open(pid, PIDFD_NONBLOCK);
    if (pidfd < 0) {
        IPC_SKIP("pidfd_open(PIDFD_NONBLOCK) 失败: %s", ipc_last_error_string());
    }
    IPC_ASSERT(pid > 0);
    close(rep[1]); rep[1] = -1;
    IPC_ASSERT(ipc_pidfd_send_signal(pidfd, 0, NULL, 0) == 0);

    /* pidfd_getfd capability probe (Yama / PTRACE_MODE_ATTACH_REALCREDS). */
    char num[32] = { 0 };
    int ready = ipc_lab_wait_readable(rep[0], 3000);
    if (ready != 1) {
        IPC_SKIP("等待子进程 fd 报告超时/失败: %s", ipc_last_error_string());
    }
    ssize_t n = read(rep[0], num, sizeof(num) - 1);
    IPC_ASSERT(n > 0);
    int target_fd = -1;
    IPC_ASSERT(ipc_lab_parse_int(num, &target_fd) == 0);
    int stolen = ipc_pidfd_getfd(pidfd, target_fd, 0);
    if (stolen >= 0) {
        IPC_ASSERT(fcntl(stolen, F_GETFD) & FD_CLOEXEC);
        ipc_test_note("pidfd_getfd 成功，取回 fd=%d 且带 FD_CLOEXEC", stolen);
        close(stolen);
    } else {
        ipc_test_note("pidfd_getfd 受策略限制 errno=%s (能力分档 5.6)",
                      ipc_last_error_string());
    }

    /* Release child; pidfd becomes readable when child exits. */
    IPC_ASSERT(write(ctrl[1], "g", 1) == 1);
    IPC_ASSERT(ipc_pidfd_wait_readable(pidfd, 3000) == 1);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "target child status=%d", st);
    IPC_ASSERT_ERRNO(ipc_pidfd_send_signal(pidfd, 0, NULL, 0), ESRCH);
    IPC_ASSERT_ERRNO(kill(pid, 0), ESRCH);
    ipc_test_note("能力分档：5.1 pidfd_send_signal / 5.3 pidfd_open / 5.6 pidfd_getfd / 5.10 PIDFD_NONBLOCK");

    close(pidfd);
    close(ctrl[0]); close(ctrl[1]); close(rep[0]);
    return ipc_test_end();

cleanup:
    if (pidfd >= 0) close(pidfd);
    if (ctrl[0] >= 0) close(ctrl[0]);
    if (ctrl[1] >= 0) close(ctrl[1]);
    if (rep[0] >= 0) close(rep[0]);
    if (rep[1] >= 0) close(rep[1]);
    return ipc_test_end();
}
