#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/io_uring_ipc.h"
#include "ipc_lab/posix_mq.h"
#include "ipc_lab/sync_primitives.h"
#include "ipc_lab/sysv_msg.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <mqueue.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/msg.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <linux/io_uring.h>

#define BENCH_WARMUP 256

static long long now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int cmp_long(const void *a, const void *b)
{
    long x = *(const long *)a, y = *(const long *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static void report(const char *name, int iters, long long total_ns, long *samples)
{
    qsort(samples, (size_t)iters, sizeof(long), cmp_long);
    long p50 = samples[iters / 2];
    long p99 = samples[(iters * 99) / 100];
    double ops = (double)iters * 1e9 / (double)total_ns;
    printf("BENCH %-16s iters=%-7d total_ms=%-9.2f ops/s=%-12.0f p50=%ldns p99=%ldns\n",
           name, iters, (double)total_ns / 1e6, ops, p50, p99);
    fflush(stdout);
}

/* Single-process loopback RTT helpers; each sample is one round trip. */

static void bench_pipe(int iters)
{
    int p[2];
    long *samples = malloc(sizeof(long) * (size_t)iters);
    if (samples == NULL || pipe2(p, O_CLOEXEC) != 0) {
        printf("BENCH %-16s SKIP: %s\n", "pipe", ipc_last_error_string());
        free(samples);
        return;
    }
    char c = 'x', r = 0;
    for (int i = 0; i < BENCH_WARMUP; ++i) {
        (void)!write(p[1], &c, 1);
        (void)!read(p[0], &r, 1);
    }
    long long t0 = now_ns();
    for (int i = 0; i < iters; ++i) {
        long long s = now_ns();
        (void)!write(p[1], &c, 1);
        (void)!read(p[0], &r, 1);
        samples[i] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    close(p[0]);
    close(p[1]);
    report("pipe", iters, total, samples);
    free(samples);
}

static void bench_unix(int iters)
{
    int sv[2];
    long *samples = malloc(sizeof(long) * (size_t)iters);
    if (samples == NULL || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        printf("BENCH %-16s SKIP: %s\n", "af_unix", ipc_last_error_string());
        free(samples);
        return;
    }
    char c = 'x', r = 0;
    for (int i = 0; i < BENCH_WARMUP; ++i) {
        (void)!send(sv[0], &c, 1, 0);
        (void)!recv(sv[1], &r, 1, 0);
    }
    long long t0 = now_ns();
    for (int i = 0; i < iters; ++i) {
        long long s = now_ns();
        (void)!send(sv[0], &c, 1, 0);
        (void)!recv(sv[1], &r, 1, 0);
        samples[i] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    close(sv[0]);
    close(sv[1]);
    report("af_unix", iters, total, samples);
    free(samples);
}

static void bench_sysv_msg(int iters)
{
    long *samples = malloc(sizeof(long) * (size_t)iters);
    int id = ipc_sysv_msg_create(IPC_PRIVATE);
    if (samples == NULL || id < 0) {
        printf("BENCH %-16s SKIP: %s\n", "sysv_msg", ipc_last_error_string());
        free(samples);
        return;
    }
    char c = 'x';
    char buf[8];
    long mtype = 0;
    for (int i = 0; i < BENCH_WARMUP; ++i) {
        (void)ipc_sysv_msg_send(id, 1, &c, 1, 0);
        (void)ipc_sysv_msg_recv(id, 1, buf, sizeof(buf), 0, &mtype);
    }
    long long t0 = now_ns();
    for (int i = 0; i < iters; ++i) {
        long long s = now_ns();
        (void)ipc_sysv_msg_send(id, 1, &c, 1, 0);
        (void)ipc_sysv_msg_recv(id, 1, buf, sizeof(buf), 0, &mtype);
        samples[i] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    (void)ipc_sysv_msg_remove(id);
    report("sysv_msg", iters, total, samples);
    free(samples);
}

static void bench_posix_mq(int iters)
{
    long *samples = malloc(sizeof(long) * (size_t)iters);
    mqd_t mq = mq_open("/ipc_lab_bench_mq", O_CREAT | O_RDWR, 0600, NULL);
    if (samples == NULL || mq == (mqd_t)-1) {
        printf("BENCH %-16s SKIP: %s\n", "posix_mq", ipc_last_error_string());
        free(samples);
        return;
    }
    char c = 'x';
    char buf[8192];
    unsigned prio = 0;
    for (int i = 0; i < BENCH_WARMUP; ++i) {
        (void)mq_send(mq, &c, 1, 1);
        (void)mq_receive(mq, buf, sizeof(buf), &prio);
    }
    long long t0 = now_ns();
    for (int i = 0; i < iters; ++i) {
        long long s = now_ns();
        (void)mq_send(mq, &c, 1, 1);
        (void)mq_receive(mq, buf, sizeof(buf), &prio);
        samples[i] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    mq_close(mq);
    (void)mq_unlink("/ipc_lab_bench_mq");
    report("posix_mq", iters, total, samples);
    free(samples);
}

/* Cross-process futex RTT over a shared memfd word. */

static _Atomic int *g_word = NULL;
static int g_bench_failed = 0;

/* Monotonically increasing sequence handshake: parent publishes odd 2i+1,
 * ponger publishes even 2i+2. EAGAIN simply means the peer already advanced. */
static int futex_ponger(int iters)
{
    for (int i = 0; i < iters; ++i) {
        if (ipc_sync_futex_wait(g_word, 2 * i + 1, 2000) != 0 && errno != EAGAIN) {
            return 50;
        }
        atomic_store(g_word, 2 * i + 2);
        if (ipc_sync_futex_wake(g_word, 1) < 0) {
            return 51;
        }
    }
    return 0;
}

static void bench_futex_cross(int iters)
{
    long *samples = malloc(sizeof(long) * (size_t)iters);
    int fd = -1;
    void *map = MAP_FAILED;
    pid_t pid = -1;
    pid_t parent = getpid();
    fd = (int)syscall(SYS_memfd_create, "ipc_lab_bench_fx",
                      (unsigned)(MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (samples == NULL || fd < 0) {
        printf("BENCH %-16s SKIP: %s\n", "futex_cross", ipc_last_error_string());
        goto done;
    }
    if (ftruncate(fd, 4096) != 0) goto done;
    map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) goto done;
    g_word = (_Atomic int *)map;
    atomic_store(g_word, 0);

    pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) _exit(128);
        _exit(futex_ponger(iters));
    }
    ipc_lab_sleep_ms(50); /* let the ponger block on FUTEX_WAIT */

    int done_iters = 0;
    long long t0 = now_ns();
    for (int i = 0; i < iters; ++i) {
        long long s = now_ns();
        atomic_store(g_word, 2 * i + 1);
        if (ipc_sync_futex_wake(g_word, 1) < 0) break;
        if (ipc_sync_futex_wait(g_word, 2 * i + 2, 2000) != 0 && errno != EAGAIN) break;
        samples[done_iters++] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    if (st != 0 || done_iters < iters) {
        printf("BENCH %-16s FAIL: ponger status=%d completed=%d/%d\n",
               "futex_cross", st, done_iters, iters);
        g_bench_failed = 1;
    } else {
        report("futex_cross", iters, total, samples);
    }
done:
    if (map != MAP_FAILED && map != NULL) munmap(map, 4096);
    if (fd >= 0) close(fd);
    free(samples);
}

/* io_uring batched NOP throughput vs getpid() syscall baseline. */

static void bench_uring_nop(int batches, int batch)
{
    ipc_uring_ring ring;
    memset(&ring, 0, sizeof(ring));
    ring.fd = -1;
    if (ipc_uring_setup_ring(&ring, (unsigned)batch) != 0) {
        printf("BENCH %-16s SKIP: %s\n", "io_uring_nop", ipc_last_error_string());
        return;
    }
    int iters = batches * batch;
    long *samples = malloc(sizeof(long) * (size_t)batches);
    if (samples == NULL) {
        ipc_uring_close_ring(&ring);
        return;
    }
    for (int b = 0; b < 2; ++b) { /* 2 warmup batches */
        for (int j = 0; j < batch; ++j) {
            uint32_t tail = atomic_load_explicit((_Atomic uint32_t *)ring.sq_tail,
                                                 memory_order_relaxed);
            struct io_uring_sqe *sqe = &ring.sqes[tail & ring.sq_mask];
            memset(sqe, 0, sizeof(*sqe));
            sqe->opcode = IORING_OP_NOP;
            sqe->user_data = (uint64_t)(tail & ring.sq_mask);
            ring.sq_array[tail & ring.sq_mask] = tail & ring.sq_mask;
            atomic_store_explicit((_Atomic uint32_t *)ring.sq_tail, tail + 1,
                                  memory_order_release);
        }
        (void)syscall(SYS_io_uring_enter, ring.fd, batch, 0, 0, NULL, 0);
        for (int j = 0; j < batch; ++j) {
            uint32_t head = atomic_load_explicit((_Atomic uint32_t *)ring.cq_head,
                                                 memory_order_relaxed);
            uint32_t tail = atomic_load_explicit((_Atomic uint32_t *)ring.cq_tail,
                                                 memory_order_acquire);
            if (head == tail) break;
            atomic_store_explicit((_Atomic uint32_t *)ring.cq_head, head + 1,
                                  memory_order_release);
        }
    }
    long long t0 = now_ns();
    for (int b = 0; b < batches; ++b) {
        long long s = now_ns();
        for (int j = 0; j < batch; ++j) {
            uint32_t tail = atomic_load_explicit((_Atomic uint32_t *)ring.sq_tail,
                                                 memory_order_relaxed);
            struct io_uring_sqe *sqe = &ring.sqes[tail & ring.sq_mask];
            memset(sqe, 0, sizeof(*sqe));
            sqe->opcode = IORING_OP_NOP;
            sqe->user_data = (uint64_t)(tail & ring.sq_mask);
            ring.sq_array[tail & ring.sq_mask] = tail & ring.sq_mask;
            atomic_store_explicit((_Atomic uint32_t *)ring.sq_tail, tail + 1,
                                  memory_order_release);
        }
        (void)syscall(SYS_io_uring_enter, ring.fd, batch, 0, 0, NULL, 0);
        int reaped = 0;
        while (reaped < batch) {
            uint32_t head = atomic_load_explicit((_Atomic uint32_t *)ring.cq_head,
                                                 memory_order_relaxed);
            uint32_t tail = atomic_load_explicit((_Atomic uint32_t *)ring.cq_tail,
                                                 memory_order_acquire);
            if (head == tail) {
                (void)syscall(SYS_io_uring_enter, ring.fd, 0, 1,
                              IORING_ENTER_GETEVENTS, NULL, 0);
                continue;
            }
            atomic_store_explicit((_Atomic uint32_t *)ring.cq_head, head + 1,
                                  memory_order_release);
            reaped++;
        }
        samples[b] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    ipc_uring_close_ring(&ring);
    printf("BENCH %-16s iters=%-7d total_ms=%-9.2f ops/s=%-12.0f batch=%d\n",
           "io_uring_nop", iters, (double)total / 1e6,
           (double)iters * 1e9 / (double)total, batch);
    free(samples);
}

static void bench_getpid(int iters)
{
    long *samples = malloc(sizeof(long) * (size_t)iters);
    if (samples == NULL) return;
    for (int i = 0; i < BENCH_WARMUP; ++i) {
        (void)getpid();
    }
    long long t0 = now_ns();
    for (int i = 0; i < iters; ++i) {
        long long s = now_ns();
        (void)getpid();
        samples[i] = (long)(now_ns() - s);
    }
    long long total = now_ns() - t0;
    report("getpid_base", iters, total, samples);
    free(samples);
}

int main(void)
{
    printf("BENCH env: %s\n", "单进程 loopback RTT；futex_cross 为 fork 双进程单字协议");
    bench_pipe(20000);
    bench_unix(20000);
    bench_sysv_msg(5000);
    bench_posix_mq(5000);
    bench_futex_cross(2000);
    bench_uring_nop(64, 64);
    bench_getpid(4096);
    return g_bench_failed;
}
