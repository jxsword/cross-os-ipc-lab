#include "ipc_lab/common.h"
#include "ipc_lab/epoll_events.h"
#include "ipc_lab/error.h"
#include "ipc_lab/fd_passing.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/io_uring_ipc.h"
#include "ipc_lab/pidfd.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef PIDFD_NONBLOCK
#define PIDFD_NONBLOCK O_NONBLOCK
#endif

#define WRITER_CHILDREN 3
#define WRITER_BLOCKS 4
#define WRITER_BLOCK 64

/* ---------- combo_shm: SCM_RIGHTS + memfd + seals (M02+M03) ---------- */

static int child_combo_shm(int sock)
{
    int fds[2] = { -1, -1 };
    int count = 0, flags = 0;
    char data[16] = { 0 };
    if (ipc_fd_recv(sock, fds, 2, &count, data, sizeof(data), &flags) != 1 ||
        count != 1 || data[0] != 'S') {
        return 10;
    }
    void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fds[0], 0);
    if (p == MAP_FAILED) {
        return 11;
    }
    for (int i = 0; i < 4096; ++i) {
        if (((unsigned char *)p)[i] != (unsigned char)(i % 251)) {
            return 12;
        }
    }
    for (int i = 0; i < 4096; ++i) {
        ((unsigned char *)p)[i] = (unsigned char)((i + 50) % 251);
    }
    munmap(p, 4096);
    close(fds[0]);
    return send(sock, "k", 1, MSG_NOSIGNAL) == 1 ? 0 : 13;
}

static void test_combo_shm(void)
{
    ipc_test_begin("S8-2 combo_shm: SCM_RIGHTS + memfd + seals");
    int sv[2] = { -1, -1 };
    int memfd = -1;
    void *map = NULL;
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        IPC_SKIP("socketpair 失败: %s", ipc_last_error_string());
    }
    if (ipc_probe_memfd(&memfd) != 0) {
        IPC_SKIP("memfd_create 不可用: %s", ipc_last_error_string());
    }
    IPC_ASSERT(ftruncate(memfd, 4096) == 0);
    map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0);
    IPC_ASSERT(map != MAP_FAILED);
    for (int i = 0; i < 4096; ++i) {
        ((unsigned char *)map)[i] = (unsigned char)(i % 251);
    }
    IPC_ASSERT(lseek(memfd, 0, SEEK_SET) == 0);

    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", sv[1]);
    const char *args[] = { fdstr, NULL };
    pid_t pid = ipc_harness_spawn("combo_shm", args, sv[1], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(sv[1]);
    sv[1] = -1;

    IPC_ASSERT(ipc_fd_send(sv[0], memfd, "S", 1) == 1);
    char ack = 0;
    IPC_ASSERT(ipc_lab_read_exact(sv[0], &ack, 1) == 1 && ack == 'k');
    for (int i = 0; i < 4096; ++i) {
        if (((unsigned char *)map)[i] != (unsigned char)((i + 50) % 251)) {
            IPC_ASSERT_MSG(0, "共享映射回写未传播（byte %d）", i);
            break;
        }
    }
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    /* Seal after unmapping writable mappings on both sides. */
    IPC_ASSERT(munmap(map, 4096) == 0);
    map = NULL;
    IPC_ASSERT(ipc_shm_memfd_seal(memfd, F_SEAL_WRITE | F_SEAL_SHRINK |
                                         F_SEAL_GROW | F_SEAL_SEAL) == 0);
    void *ro = mmap(NULL, 4096, PROT_READ, MAP_SHARED, memfd, 0);
    IPC_ASSERT(ro != MAP_FAILED);
    IPC_ASSERT(((unsigned char *)ro)[0] == (unsigned char)((0 + 50) % 251));
    munmap(ro, 4096);
    void *wr = mmap(NULL, 4096, PROT_WRITE, MAP_SHARED, memfd, 0);
    IPC_ASSERT_MSG(wr == MAP_FAILED && (errno == EACCES || errno == EPERM),
                   "sealed PROT_WRITE mmap errno=%s", ipc_last_error_string());
    close(memfd);
    close(sv[0]);
    (void)ipc_test_end();
    return;
cleanup:
    if (map != NULL && map != MAP_FAILED) munmap(map, 4096);
    if (memfd >= 0) close(memfd);
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    (void)ipc_test_end();
}

/* ---------- combo_getfd: pidfd_getfd + SCM_RIGHTS (M12+M02) ---------- */

static int child_combo_getfd(int ctrl_r, int report_w, int rights)
{
    int fd = (int)syscall(SYS_memfd_create, "ipc_lab_combo", MFD_CLOEXEC);
    if (fd < 0) {
        return 20;
    }
    if (write(fd, "G", 1) != 1 || lseek(fd, 0, SEEK_SET) != 0) {
        return 21;
    }
    char num[16];
    int n = snprintf(num, sizeof(num), "%d", fd);
    if (write(report_w, num, (size_t)n) != n) {
        return 22;
    }
    /* Wait for the fd echoed back through SCM_RIGHTS. */
    struct pollfd pfd = { .fd = rights, .events = POLLIN };
    if (poll(&pfd, 1, 3000) != 1) {
        return 23;
    }
    int got[2] = { -1, -1 };
    int count = 0, flags = 0;
    char data[16] = { 0 };
    if (ipc_fd_recv(rights, got, 2, &count, data, sizeof(data), &flags) != 1 ||
        count != 1) {
        return 24;
    }
    char c = 0;
    if (read(got[0], &c, 1) != 1 || c != 'G') {
        return 25;
    }
    close(got[0]);
    close(fd);
    if (send(rights, "d", 1, MSG_NOSIGNAL) != 1) {
        return 26;
    }
    /* Hold the process open until the parent releases it (pidfd poll target). */
    struct pollfd gfd = { .fd = ctrl_r, .events = POLLIN };
    if (poll(&gfd, 1, 3000) != 1) {
        return 27;
    }
    char go = 0;
    if (read(ctrl_r, &go, 1) != 1 || go != 'g') {
        return 28;
    }
    return 0;
}

static void test_combo_getfd(void)
{
    ipc_test_begin("S8-2 combo_getfd: pidfd_getfd + SCM_RIGHTS 回传");
    int ctrl[2] = { -1, -1 };
    int rep[2] = { -1, -1 };
    int sv[2] = { -1, -1 };
    int pidfd = -1;
    if (pipe2(ctrl, O_CLOEXEC) != 0 || pipe2(rep, O_CLOEXEC) != 0 ||
        socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        IPC_SKIP("pipe/socketpair 失败: %s", ipc_last_error_string());
    }
    IPC_ASSERT(fcntl(rep[1], F_SETFD, 0) == 0);
    IPC_ASSERT(fcntl(sv[1], F_SETFD, 0) == 0); /* rights socket must survive exec */
    char ctrl_r[16], rep_w[16], rights[16];
    snprintf(ctrl_r, sizeof(ctrl_r), "%d", ctrl[0]);
    snprintf(rep_w, sizeof(rep_w), "%d", rep[1]);
    snprintf(rights, sizeof(rights), "%d", sv[1]);
    const char *args[] = { ctrl_r, rep_w, rights, NULL };
    pid_t pid = ipc_harness_spawn("combo_getfd", args, ctrl[0], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(rep[1]);
    rep[1] = -1;
    close(sv[1]);
    sv[1] = -1;

    pidfd = ipc_pidfd_open(pid, PIDFD_NONBLOCK);
    if (pidfd < 0) {
        IPC_SKIP("pidfd_open 失败: %s", ipc_last_error_string());
    }
    char num[32] = { 0 };
    if (ipc_lab_wait_readable(rep[0], 3000) != 1) {
        IPC_SKIP("等待子进程 fd 报告失败: %s", ipc_last_error_string());
    }
    IPC_ASSERT(read(rep[0], num, sizeof(num) - 1) > 0);
    int target_fd = -1;
    IPC_ASSERT(ipc_lab_parse_int(num, &target_fd) == 0);
    int stolen = ipc_pidfd_getfd(pidfd, target_fd, 0);
    if (stolen < 0) {
        IPC_SKIP("pidfd_getfd 受策略限制: %s", ipc_last_error_string());
    }
    IPC_ASSERT(ipc_fd_send(sv[0], stolen, "R", 1) == 1);
    close(stolen);
    char ack = 0;
    IPC_ASSERT(ipc_lab_read_exact(sv[0], &ack, 1) == 1 && ack == 'd');

    IPC_ASSERT(write(ctrl[1], "g", 1) == 1);
    IPC_ASSERT(ipc_pidfd_wait_readable(pidfd, 3000) == 1);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    IPC_ASSERT_ERRNO(ipc_pidfd_send_signal(pidfd, 0, NULL, 0), ESRCH);
    close(pidfd);
    close(ctrl[0]);
    close(ctrl[1]);
    close(rep[0]);
    close(sv[0]);
    (void)ipc_test_end();
    return;
cleanup:
    if (pidfd >= 0) close(pidfd);
    if (ctrl[0] >= 0) close(ctrl[0]);
    if (ctrl[1] >= 0) close(ctrl[1]);
    if (rep[0] >= 0) close(rep[0]);
    if (rep[1] >= 0) close(rep[1]);
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    (void)ipc_test_end();
}

/* ---------- combo_epoll_uring: epoll + io_uring shared ring (M11+M13) ---------- */

static void test_combo_epoll_uring(void)
{
    ipc_test_begin("S8-2 combo_epoll_uring: epoll 唤醒 + uring READV");
    ipc_uring_ring ring;
    memset(&ring, 0, sizeof(ring));
    ring.fd = -1;
    int p[2] = { -1, -1 };
    int ep = -1;
    if (ipc_uring_setup_ring(&ring, 8) != 0) {
        IPC_SKIP("io_uring_setup 失败: %s", ipc_last_error_string());
    }
    IPC_ASSERT(pipe2(p, O_CLOEXEC | O_NONBLOCK) == 0);
    ep = ipc_epoll_create(0);
    IPC_ASSERT(ep >= 0);
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.events = EPOLLIN;
    ev.data.u64 = 77;
    IPC_ASSERT(epoll_ctl(ep, EPOLL_CTL_ADD, p[0], &ev) == 0);

    char rbuf[64] = { 0 };
    struct iovec riov = { .iov_base = rbuf, .iov_len = sizeof("URING-EPOLL") - 1 };
    IPC_ASSERT(ipc_uring_submit_readv(&ring, p[0], &riov, 1, -1, 301) == 1);

    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) {
            _exit(128);
        }
        static const char payload[] = "URING-EPOLL";
        struct iovec wiov = { .iov_base = (void *)payload,
                              .iov_len = sizeof(payload) - 1 };
        if (ipc_uring_submit_writev(&ring, p[1], &wiov, 1, -1, 302) < 0) {
            _exit(30);
        }
        for (int i = 0; i < 50; ++i) {
            struct io_uring_cqe *cqe = NULL;
            if (ipc_uring_wait_cqe(&ring, &cqe, 100) != 0) {
                continue;
            }
            int res = cqe->res;
            uint64_t ud = cqe->user_data;
            ipc_uring_advance_cq(&ring);
            if (ud == 302) {
                _exit(res == (int)(sizeof(payload) - 1) ? 0 : 31);
            }
        }
        _exit(32);
    }
    IPC_ASSERT(pid > 0);

    struct epoll_event out;
    IPC_ASSERT(ipc_epoll_wait(ep, &out, 1, 2000) == 1 && out.data.u64 == 77);
    int found = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 3000;
    while (!found && ipc_lab_now_ms() < deadline) {
        struct io_uring_cqe *cqe = NULL;
        if (ipc_uring_wait_cqe(&ring, &cqe, 100) != 0) {
            continue;
        }
        int res = cqe->res;
        uint64_t ud = cqe->user_data;
        ipc_uring_advance_cq(&ring);
        if (ud == 301) {
            IPC_ASSERT(res == (int)sizeof("URING-EPOLL") - 1);
            IPC_ASSERT(memcmp(rbuf, "URING-EPOLL", sizeof("URING-EPOLL") - 1) == 0);
            found = 1;
        }
    }
    IPC_ASSERT(found == 1);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "uring writer child status=%d", st);
    close(p[0]);
    close(p[1]);
    close(ep);
    ipc_uring_close_ring(&ring);
    (void)ipc_test_end();
    return;
cleanup:
    if (p[0] >= 0) close(p[0]);
    if (p[1] >= 0) close(p[1]);
    if (ep >= 0) close(ep);
    ipc_uring_close_ring(&ring);
    (void)ipc_test_end();
}

/* ---------- combo_multiproducer: epoll aggregation (M11) ---------- */

static int child_writer(int fd, unsigned char fill)
{
    unsigned char block[WRITER_BLOCK];
    memset(block, fill, sizeof(block));
    (void)ipc_lab_set_nonblock(fd);
    int sent = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 3000;
    while (sent < WRITER_BLOCKS && ipc_lab_now_ms() < deadline) {
        struct pollfd pfd = { .fd = fd, .events = POLLOUT };
        int r = poll(&pfd, 1, 100);
        if (r > 0 && (pfd.revents & POLLOUT)) {
            ssize_t n = write(fd, block, sizeof(block));
            if (n == (ssize_t)sizeof(block)) {
                sent++;
            } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
                return 40;
            }
        }
    }
    return sent == WRITER_BLOCKS ? 0 : 41;
}

static void test_combo_multiproducer(void)
{
    ipc_test_begin("S8-2 combo_multiproducer: 单 epoll 汇聚 3 写者");
    int p[2] = { -1, -1 };
    int ep = -1;
    if (pipe2(p, O_CLOEXEC | O_NONBLOCK) != 0) {
        IPC_SKIP("pipe2 失败: %s", ipc_last_error_string());
    }
    ep = ipc_epoll_create(0);
    IPC_ASSERT(ep >= 0);
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.data.u64 = 88;
    ev.events = EPOLLIN | EPOLLEXCLUSIVE;
    if (epoll_ctl(ep, EPOLL_CTL_ADD, p[0], &ev) == 0) {
        ipc_test_note("EPOLLEXCLUSIVE 注册成功");
    } else {
        ipc_test_note("EPOLLEXCLUSIVE 不适用 errno=%s，回退普通注册",
                      ipc_last_error_string());
        ev.events = EPOLLIN;
        if (epoll_ctl(ep, EPOLL_CTL_ADD, p[0], &ev) != 0) {
            IPC_SKIP("epoll_ctl 失败: %s", ipc_last_error_string());
        }
    }

    pid_t pids[WRITER_CHILDREN] = { 0 };
    for (int i = 0; i < WRITER_CHILDREN; ++i) {
        char fdstr[16], fillstr[8];
        snprintf(fdstr, sizeof(fdstr), "%d", p[1]);
        snprintf(fillstr, sizeof(fillstr), "%d", 'A' + i);
        const char *args[] = { fdstr, fillstr, NULL };
        pids[i] = ipc_harness_spawn("mwriter", args, p[1], IPC_LAB_TIMEOUT_MS);
        IPC_ASSERT(pids[i] > 0);
    }
    close(p[1]);
    p[1] = -1;

    long counts[WRITER_CHILDREN] = { 0, 0, 0 };
    long unexpected = 0;
    long total = 0;
    const long expect_total = (long)WRITER_CHILDREN * WRITER_BLOCKS * WRITER_BLOCK;
    long long deadline = (long long)ipc_lab_now_ms() + 4000;
    while (total < expect_total && ipc_lab_now_ms() < deadline) {
        struct epoll_event out;
        int n = ipc_epoll_wait(ep, &out, 1, 200);
        if (n <= 0) {
            continue;
        }
        unsigned char buf[512];
        ssize_t got = read(p[0], buf, sizeof(buf));
        if (got <= 0) {
            if (got < 0 && errno == EAGAIN) {
                continue;
            }
            break;
        }
        total += got;
        for (ssize_t i = 0; i < got; ++i) {
            int idx = buf[i] - 'A';
            if (idx >= 0 && idx < WRITER_CHILDREN) {
                counts[idx]++;
            } else {
                unexpected++;
            }
        }
    }
    IPC_ASSERT(unexpected == 0);
    for (int i = 0; i < WRITER_CHILDREN; ++i) {
        IPC_ASSERT_MSG(counts[i] == (long)WRITER_BLOCKS * WRITER_BLOCK,
                       "写者 %d 字节数 %ld != %d", i, counts[i],
                       WRITER_BLOCKS * WRITER_BLOCK);
    }
    for (int i = 0; i < WRITER_CHILDREN; ++i) {
        int st = ipc_harness_wait(pids[i], IPC_LAB_TIMEOUT_MS);
        IPC_ASSERT_MSG(st == 0, "writer %d status=%d", i, st);
    }
    close(p[0]);
    close(ep);
    (void)ipc_test_end();
    return;
cleanup:
    if (p[0] >= 0) close(p[0]);
    if (p[1] >= 0) close(p[1]);
    if (ep >= 0) close(ep);
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "combo_shm") == 0 && argc >= 4) {
            int sock;
            ipc_lab_parse_int(argv[3], &sock);
            return child_combo_shm(sock);
        }
        if (strcmp(argv[2], "combo_getfd") == 0 && argc >= 6) {
            int ctrl_r, report_w, rights;
            ipc_lab_parse_int(argv[3], &ctrl_r);
            ipc_lab_parse_int(argv[4], &report_w);
            ipc_lab_parse_int(argv[5], &rights);
            return child_combo_getfd(ctrl_r, report_w, rights);
        }
        if (strcmp(argv[2], "mwriter") == 0 && argc >= 5) {
            int fd, fill;
            ipc_lab_parse_int(argv[3], &fd);
            ipc_lab_parse_int(argv[4], &fill);
            return child_writer(fd, (unsigned char)fill);
        }
        return 99;
    }

    test_combo_shm();
    test_combo_getfd();
    test_combo_epoll_uring();
    test_combo_multiproducer();
    return ipc_test_cumulative_failed > 0 ? 1 : 0;
}
