#include "ipc_lab/error.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static void test_env(void)
{
    ipc_test_begin("M16 只读环境与策略探针");
    IPC_ASSERT(ipc_probe_headers() == 0);
    ipc_probe_env_summary();

    int fd = -1;
    int rc = ipc_probe_memfd(&fd);
    ipc_test_note("memfd_create: %s", rc == 0 ? "PASS" : ipc_last_error_string());
    if (rc == 0) close(fd);

    rc = ipc_probe_pidfd(&fd);
    ipc_test_note("pidfd_open: %s", rc == 0 ? "PASS" : ipc_last_error_string());
    if (rc == 0) close(fd);

    rc = ipc_probe_io_uring();
    ipc_test_note("io_uring_setup: %s", rc == 0 ? "PASS" : ipc_last_error_string());

    struct rlimit rl;
    ipc_test_note("RLIMIT_MSGQUEUE=%d", getrlimit(RLIMIT_MSGQUEUE, &rl));
    ipc_test_note("_SC_MQ_PRIO_MAX=%ld", sysconf(_SC_MQ_PRIO_MAX));
    IPC_ASSERT(1);
    (void)ipc_test_end();
}

static void test_ipc_ns(void)
{
    ipc_test_begin("M16 乙型 12.1 IPC namespace 隔离探针");
    if (ipc_probe_unshare_ipc_ns() != 0) {
        ipc_test_note("unshare(CLONE_NEWIPC) errno=%s", ipc_last_error_string());
        IPC_SKIP("乙型 12.1: unshare(CLONE_NEWIPC) 被拒绝: %s",
                 ipc_last_error_string());
    }
    IPC_ASSERT(1);
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

static void test_io_uring_policy(void)
{
    ipc_test_begin("M16 乙型 12.2 io_uring 策略探针");
    if (ipc_probe_io_uring() != 0) {
        ipc_test_note("io_uring_setup errno=%s", ipc_last_error_string());
        IPC_SKIP("乙型 12.2: io_uring_setup 被拒绝: %s",
                 ipc_last_error_string());
    }
    IPC_ASSERT(1);
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    const char *which = (argc >= 3 && strcmp(argv[1], "--case") == 0) ? argv[2] : "env";
    if (strcmp(which, "ipc_ns") == 0) {
        test_ipc_ns();
        return ipc_test_end();
    }
    if (strcmp(which, "io_uring_policy") == 0) {
        test_io_uring_policy();
        return ipc_test_end();
    }
    test_env();
    return ipc_test_end();
}
