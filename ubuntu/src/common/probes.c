#include "ipc_lab/probes.h"
#include "ipc_lab/error.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/msg.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <threads.h>
#include <unistd.h>
#include <linux/io_uring.h>

int ipc_probe_headers(void)
{
#if !defined(__STDC_VERSION__) || __STDC_VERSION__ != 201710L
#error "C17 (__STDC_VERSION__ == 201710L) is required"
#endif
    struct io_uring_params p;
    memset(&p, 0, sizeof(p));
    struct mq_attr a;
    memset(&a, 0, sizeof(a));
    struct signalfd_siginfo si;
    memset(&si, 0, sizeof(si));
    thrd_t t;
    (void)t;
    return sizeof(p) > 0 && sizeof(a) > 0 && sizeof(si) > 0 ? 0 : -1;
}

int ipc_probe_memfd(int *out_fd)
{
    int fd = (int)syscall(SYS_memfd_create, "ipc_lab_probe",
                          MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (fd < 0) {
        return -1;
    }
    if (out_fd != NULL) {
        *out_fd = fd;
    } else {
        close(fd);
    }
    return 0;
}

int ipc_probe_pidfd(int *out_fd)
{
    int fd = (int)syscall(SYS_pidfd_open, getpid(), 0);
    if (fd < 0) {
        return -1;
    }
    if (out_fd != NULL) {
        *out_fd = fd;
    } else {
        close(fd);
    }
    return 0;
}

int ipc_probe_io_uring(void)
{
    struct io_uring_params params;
    memset(&params, 0, sizeof(params));
    int fd = (int)syscall(SYS_io_uring_setup, 8, &params);
    if (fd < 0) {
        return -1;
    }
    ipc_log("PROBE", "io_uring_setup(8) OK: features=0x%x sq_entries=%u cq_entries=%u",
            params.features, params.sq_entries, params.cq_entries);
    close(fd);
    return 0;
}

int ipc_probe_unshare_ipc_ns(void)
{
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) {
            _exit(128);
        }
        if (syscall(SYS_unshare, CLONE_NEWIPC) == 0) {
            _exit(0);
        }
        int e = errno;
        _exit(e > 0 && e < 128 ? e : 129);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return -1;
        }
    }
    if (WIFEXITED(status)) {
        int code = WEXITSTATUS(status);
        if (code == 0) {
            return 0;
        }
        errno = code < 128 ? code : ECHILD;
    } else {
        errno = ECHILD;
    }
    return -1;
}

int ipc_probe_posix_mq(const char *name)
{
    mqd_t mq = mq_open(name, O_CREAT | O_EXCL | O_RDWR, 0600, NULL);
    if (mq == (mqd_t)-1) {
        return -1;
    }
    int rc = mq_unlink(name);
    int saved = errno;
    (void)mq_close(mq);
    if (rc != 0) {
        errno = saved;
        return -1;
    }
    return 0;
}

static void ipc_probe_read_int(const char *path)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        ipc_log("ENV ", "%s: %s", path, ipc_last_error_string());
        return;
    }
    char buf[128];
    if (fgets(buf, sizeof(buf), f) != NULL) {
        buf[strcspn(buf, "\r\n")] = '\0';
        ipc_log("ENV ", "%s = %s", path, buf);
    }
    fclose(f);
}

static void ipc_probe_stat_path(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0) {
        ipc_log("ENV ", "path %s: present (mode=%o)", path, (unsigned)(st.st_mode & 0777));
    } else {
        ipc_log("ENV ", "path %s: %s", path, ipc_last_error_string());
    }
}

void ipc_probe_env_summary(void)
{
    FILE *f = fopen("/proc/self/status", "r");
    if (f != NULL) {
        char line[256];
        while (fgets(line, sizeof(line), f) != NULL) {
            if (strncmp(line, "Seccomp", 7) == 0) {
                line[strcspn(line, "\r\n")] = '\0';
                ipc_log("ENV ", "%s", line);
            }
        }
        fclose(f);
    }
    ipc_probe_read_int("/proc/sys/kernel/io_uring_disabled");
    ipc_probe_read_int("/proc/sys/fs/mqueue/msg_max");
    ipc_probe_read_int("/proc/sys/fs/mqueue/msgsize_max");
    ipc_probe_read_int("/proc/sys/fs/mqueue/queues_max");
    ipc_probe_read_int("/proc/sys/kernel/msgmax");
    ipc_probe_read_int("/proc/sys/kernel/msgmnb");
    ipc_probe_stat_path("/dev/mqueue");
    ipc_probe_stat_path("/dev/shm");
    ipc_probe_stat_path("/dev/binder");

    struct rlimit rl;
    if (getrlimit(RLIMIT_MSGQUEUE, &rl) == 0) {
        ipc_log("ENV ", "RLIMIT_MSGQUEUE cur=%llu max=%llu",
                (unsigned long long)rl.rlim_cur, (unsigned long long)rl.rlim_max);
    }
    long prio = sysconf(_SC_MQ_PRIO_MAX);
    ipc_log("ENV ", "_SC_MQ_PRIO_MAX = %ld", prio);
}
