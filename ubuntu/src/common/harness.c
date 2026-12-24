#include "ipc_lab/harness.h"
#include "ipc_lab/error.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define IPC_HARNESS_MAX_ARGS 24

pid_t ipc_harness_spawn(const char *role, const char *const *extra_args,
                        int inherit_fd, int timeout_ms)
{
    (void)timeout_ms;
    char *argv[IPC_HARNESS_MAX_ARGS + 5];
    int argc = 0;
    argv[argc++] = (char *)"/proc/self/exe";
    argv[argc++] = (char *)"--child";
    argv[argc++] = (char *)role;
    for (int i = 0; extra_args != NULL && extra_args[i] != NULL; ++i) {
        if (argc >= IPC_HARNESS_MAX_ARGS + 3) {
            errno = E2BIG;
            return -1;
        }
        argv[argc++] = (char *)extra_args[i];
    }
    argv[argc] = NULL;

    pid_t parent_pid = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        /* Async-signal-safe only until execv succeeds. */
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent_pid) {
            _exit(128);
        }
        setpgid(0, 0);
        if (inherit_fd >= 0) {
            fcntl(inherit_fd, F_SETFD, 0);
        }
        execv("/proc/self/exe", argv);
        _exit(127);
    }

    /* Parent also calls setpgid to avoid the exec race (EACCES is fine). */
    (void)setpgid(pid, pid);
    return pid;
}

static long long ipc_monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return -1;
    }
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void ipc_harness_kill_group(pid_t pid)
{
    if (pid > 0) {
        (void)kill(-pid, SIGKILL);
        (void)kill(pid, SIGKILL);
    }
}

int ipc_harness_wait(pid_t pid, int timeout_ms)
{
    if (pid <= 0) {
        return -1;
    }
    long long deadline = ipc_monotonic_ms() + timeout_ms;
    struct timespec pause;
    pause.tv_sec = 0;
    pause.tv_nsec = 2000000L; /* 2 ms */

    for (;;) {
        int status = 0;
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            if (WIFEXITED(status)) {
                return WEXITSTATUS(status);
            }
            if (WIFSIGNALED(status)) {
                ipc_log("HARNESS", "子进程 %ld 被信号 %d 终止",
                        (long)pid, WTERMSIG(status));
                return 128 + WTERMSIG(status);
            }
            return -1;
        }
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == ECHILD) {
                return -1;
            }
            ipc_log("HARNESS", "waitpid 失败: %s", ipc_last_error_string());
            return -1;
        }
        if (ipc_monotonic_ms() >= deadline) {
            ipc_log("HARNESS", "子进程 %ld 等待超时 (%d ms)，发送 SIGKILL",
                    (long)pid, timeout_ms);
            ipc_harness_kill_group(pid);
            for (int i = 0; i < 50; ++i) {
                int st = 0;
                pid_t w = waitpid(pid, &st, WNOHANG);
                if (w == pid || (w < 0 && errno == ECHILD)) {
                    break;
                }
                nanosleep(&pause, NULL);
            }
            return -1;
        }
        nanosleep(&pause, NULL);
    }
}

void ipc_harness_child_check_parent(pid_t expected_parent)
{
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    if (getppid() != expected_parent) {
        _exit(128);
    }
}
