#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>
#include <linux/fanotify.h>

#ifndef SHM_HUGETLB
#define SHM_HUGETLB 04000
#endif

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

/* ---------- S8-4 process_vm_readv probe ---------- */

static unsigned char g_pvm_buf[64];

static int child_pvm(int ctrl_r, int report_w)
{
    for (size_t i = 0; i < sizeof(g_pvm_buf); ++i) {
        g_pvm_buf[i] = (unsigned char)(i % 251);
    }
    char addr[32];
    int n = snprintf(addr, sizeof(addr), "%lu",
                     (unsigned long)(uintptr_t)g_pvm_buf);
    if (write(report_w, addr, (size_t)n) != n) {
        return 60;
    }
    /* Stay alive until the parent has read the buffer remotely. */
    struct pollfd pfd = { .fd = ctrl_r, .events = POLLIN };
    if (poll(&pfd, 1, 3000) != 1) {
        return 61;
    }
    char go = 0;
    if (read(ctrl_r, &go, 1) != 1 || go != 'g') {
        return 62;
    }
    return 0;
}

static void test_process_vm(void)
{
    ipc_test_begin("S8-4 process_vm_readv 跨进程内存读取探针");
    int rep[2] = { -1, -1 };
    int ctrl[2] = { -1, -1 };
    if (pipe2(rep, O_CLOEXEC) != 0 || pipe2(ctrl, O_CLOEXEC) != 0) {
        IPC_SKIP("pipe2 失败: %s", ipc_last_error_string());
    }
    IPC_ASSERT(fcntl(rep[1], F_SETFD, 0) == 0);
    char rep_w[16], ctrl_r[16];
    snprintf(rep_w, sizeof(rep_w), "%d", rep[1]);
    snprintf(ctrl_r, sizeof(ctrl_r), "%d", ctrl[0]);
    const char *args[] = { ctrl_r, rep_w, NULL };
    pid_t pid = ipc_harness_spawn("pvm", args, ctrl[0], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(rep[1]);
    rep[1] = -1;

    if (ipc_lab_wait_readable(rep[0], 3000) != 1) {
        IPC_SKIP("等待子进程地址报告失败: %s", ipc_last_error_string());
    }
    char addr[32] = { 0 };
    IPC_ASSERT(read(rep[0], addr, sizeof(addr) - 1) > 0);
    unsigned long remote_addr = strtoul(addr, NULL, 10);
    IPC_ASSERT(remote_addr != 0);

    unsigned char local[64];
    struct iovec liov = { .iov_base = local, .iov_len = sizeof(local) };
    struct iovec riov = { .iov_base = (void *)(uintptr_t)remote_addr,
                          .iov_len = sizeof(local) };
    ssize_t n = process_vm_readv(pid, &liov, 1, &riov, 1, 0);
    if (n < 0) {
        ipc_test_note("process_vm_readv errno=%s", ipc_last_error_string());
        IPC_SKIP("process_vm_readv 被拒绝: %s", ipc_last_error_string());
    }
    IPC_ASSERT(n == (ssize_t)sizeof(local));
    for (size_t i = 0; i < sizeof(local); ++i) {
        if (local[i] != (unsigned char)(i % 251)) {
            IPC_ASSERT_MSG(0, "process_vm_readv 字节 %zu 不匹配", i);
            break;
        }
    }
    IPC_ASSERT(write(ctrl[1], "g", 1) == 1);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    close(rep[0]);
    close(ctrl[0]);
    close(ctrl[1]);
    rep[0] = -1;
    (void)ipc_test_end();
    return;
cleanup:
    if (rep[0] >= 0) close(rep[0]);
    if (rep[1] >= 0) close(rep[1]);
    if (ctrl[0] >= 0) close(ctrl[0]);
    if (ctrl[1] >= 0) close(ctrl[1]);
    (void)ipc_test_end();
}

/* ---------- S8-4 fanotify probe ---------- */

static void test_fanotify(void)
{
    ipc_test_begin("S8-4 fanotify 能力探针");
    long fd = syscall(SYS_fanotify_init, (unsigned long)FAN_CLASS_NOTIF,
                      (unsigned long)(O_RDONLY | O_CLOEXEC));
    if (fd < 0) {
        ipc_test_note("fanotify_init errno=%s", ipc_last_error_string());
        IPC_SKIP("fanotify_init 被拒绝: %s", ipc_last_error_string());
    }
    close((int)fd);
    IPC_ASSERT(1);
    ipc_test_note("fanotify_init 可用（需 CAP_SYS_ADMIN 场景下已具备）");
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

/* ---------- S8-4 hugetlb probe ---------- */

static void test_hugetlb(void)
{
    ipc_test_begin("S8-4 MAP_HUGETLB / SHM_HUGETLB 探针");
    size_t sz = 2 * 1024 * 1024;
    void *p = mmap(NULL, sz, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB, -1, 0);
    if (p == MAP_FAILED) {
        ipc_test_note("MAP_HUGETLB mmap errno=%s", ipc_last_error_string());
        IPC_SKIP("MAP_HUGETLB 不可用: %s", ipc_last_error_string());
    }
    memset(p, 0x5A, sz);
    IPC_ASSERT(((unsigned char *)p)[0] == 0x5A);
    munmap(p, sz);

    int id = shmget(IPC_PRIVATE, sz, IPC_CREAT | IPC_EXCL | SHM_HUGETLB | 0600);
    if (id < 0) {
        ipc_test_note("SHM_HUGETLB shmget errno=%s", ipc_last_error_string());
        IPC_SKIP("SHM_HUGETLB 不可用: %s", ipc_last_error_string());
    }
    (void)shmctl(id, IPC_RMID, NULL);
    IPC_ASSERT(1);
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

/* ---------- S8-4 vmsplice + tee probe ---------- */

static void test_vmsplice_tee(void)
{
    ipc_test_begin("S8-4 vmsplice/tee 能力探针");
    int a[2] = { -1, -2 };
    int b[2] = { -1, -1 };
    if (pipe2(a, O_CLOEXEC) != 0 || pipe2(b, O_CLOEXEC) != 0) {
        IPC_SKIP("pipe2 失败: %s", ipc_last_error_string());
    }
    const char *data = "vmsplice-tee-data";
    size_t len = strlen(data);
    struct iovec iov = { .iov_base = (void *)data, .iov_len = len };
    ssize_t wv = vmsplice(a[1], &iov, 1, 0);
    if (wv < 0) {
        ipc_test_note("vmsplice errno=%s", ipc_last_error_string());
        IPC_SKIP("vmsplice 不可用: %s", ipc_last_error_string());
    }
    ssize_t tw = tee(a[0], b[1], (size_t)wv, 0);
    if (tw < 0) {
        ipc_test_note("tee errno=%s", ipc_last_error_string());
        IPC_SKIP("tee 不可用: %s", ipc_last_error_string());
    }
    IPC_ASSERT(tw == wv);
    char buf[64] = { 0 };
    IPC_ASSERT(ipc_lab_read_exact(b[0], buf, (size_t)tw) == tw &&
               memcmp(buf, data, len) == 0);
    /* tee does not consume the source pipe. */
    IPC_ASSERT(ipc_lab_read_exact(a[0], buf, (size_t)wv) == wv &&
               memcmp(buf, data, len) == 0);
    close(a[0]);
    close(a[1]);
    close(b[0]);
    close(b[1]);
    (void)ipc_test_end();
    return;
cleanup:
    if (a[0] >= 0) close(a[0]);
    if (a[1] >= 0) close(a[1]);
    if (b[0] >= 0) close(b[0]);
    if (b[1] >= 0) close(b[1]);
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 5 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "pvm") == 0) {
        int ctrl_r, report_w;
        ipc_lab_parse_int(argv[3], &ctrl_r);
        ipc_lab_parse_int(argv[4], &report_w);
        return child_pvm(ctrl_r, report_w);
    }
    const char *which = (argc >= 3 && strcmp(argv[1], "--case") == 0) ? argv[2] : "env";
    if (strcmp(which, "ipc_ns") == 0) {
        test_ipc_ns();
        return ipc_test_end();
    }
    if (strcmp(which, "io_uring_policy") == 0) {
        test_io_uring_policy();
        return ipc_test_end();
    }
    if (strcmp(which, "process_vm") == 0) {
        test_process_vm();
        return ipc_test_end();
    }
    if (strcmp(which, "fanotify") == 0) {
        test_fanotify();
        return ipc_test_end();
    }
    if (strcmp(which, "hugetlb") == 0) {
        test_hugetlb();
        return ipc_test_end();
    }
    if (strcmp(which, "vmsplice_tee") == 0) {
        test_vmsplice_tee();
        return ipc_test_end();
    }
    test_env();
    return ipc_test_end();
}
