#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/io_uring_ipc.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/uio.h>
#include <unistd.h>

static const char PAYLOAD[] = "URING-IPC";

static int child_ring_writer(ipc_uring_ring *r, int pipe_w)
{
    /* Async-signal-safe path: only atomics, syscalls and _exit. */
    struct iovec iov = { .iov_base = (void *)PAYLOAD, .iov_len = sizeof(PAYLOAD) - 1 };
    if (ipc_uring_submit_writev(r, pipe_w, &iov, 1, -1, 2) < 0) {
        _exit(20);
    }
    for (int i = 0; i < 50; ++i) {
        struct io_uring_cqe *cqe = NULL;
        if (ipc_uring_wait_cqe(r, &cqe, 100) != 0) {
            continue;
        }
        int res = cqe->res;
        uint64_t ud = cqe->user_data;
        ipc_uring_advance_cq(r);
        if (ud == 2) {
            _exit(res == (int)(sizeof(PAYLOAD) - 1) ? 0 : 21);
        }
    }
    _exit(22);
}

int main(void)
{
    ipc_test_begin("M13 io_uring bare UAPI (NOP + 双进程共享环 READV/WRITEV)");
    ipc_uring_ring ring;
    memset(&ring, 0, sizeof(ring));
    ring.fd = -1;
    int p[2] = { -1, -1 };

    if (ipc_uring_setup_ring(&ring, 8) != 0) {
        int e = errno;
        ipc_test_note("io_uring_setup errno=%s, /proc/sys/kernel/io_uring_disabled 只读",
                      ipc_format_errno(e));
        IPC_SKIP("io_uring_setup 受策略限制: %s", ipc_format_errno(e));
    }
    ipc_test_note("features=0x%x SINGLE_MMAP=%d SQPOLL_NONFIXED=%d sq_entries=%u cq_entries=%u",
                  ring.params.features,
                  !!(ring.params.features & IORING_FEAT_SINGLE_MMAP),
                  !!(ring.params.features & IORING_FEAT_SQPOLL_NONFIXED),
                  ring.params.sq_entries, ring.params.cq_entries);

    /* NOP probe on shared SQ/CQ ring. */
    IPC_ASSERT(ipc_uring_submit_nop(&ring, 1) == 1);
    struct io_uring_cqe *cqe = NULL;
    IPC_ASSERT(ipc_uring_wait_cqe(&ring, &cqe, 2000) == 0);
    IPC_ASSERT(cqe->res == 0 && cqe->user_data == 1);
    ipc_uring_advance_cq(&ring);

    /* Dual-process shared ring through pipe. */
    IPC_ASSERT(pipe2(p, O_CLOEXEC | O_NONBLOCK) == 0);
    char rbuf[64] = { 0 };
    struct iovec riov = { .iov_base = rbuf, .iov_len = sizeof(PAYLOAD) - 1 };
    IPC_ASSERT(ipc_uring_submit_readv(&ring, p[0], &riov, 1, -1, 101) == 1);

    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) {
            _exit(128);
        }
        int st = child_ring_writer(&ring, p[1]);
        _exit(st);
    }
    IPC_ASSERT(pid > 0);

    int found = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 3000;
    while (!found && ipc_lab_now_ms() < deadline) {
        cqe = NULL;
        if (ipc_uring_wait_cqe(&ring, &cqe, 100) != 0) {
            continue;
        }
        int res = cqe->res;
        uint64_t ud = cqe->user_data;
        ipc_uring_advance_cq(&ring);
        if (ud == 101) {
            IPC_ASSERT(res == (int)(sizeof(PAYLOAD) - 1));
            IPC_ASSERT(memcmp(rbuf, PAYLOAD, sizeof(PAYLOAD) - 1) == 0);
            found = 1;
        }
    }
    IPC_ASSERT(found == 1);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "io_uring child status=%d", st);

    close(p[0]); close(p[1]);
    ipc_uring_close_ring(&ring);
    return ipc_test_end();

cleanup:
    if (p[0] >= 0) close(p[0]);
    if (p[1] >= 0) close(p[1]);
    ipc_uring_close_ring(&ring);
    return ipc_test_end();
}
