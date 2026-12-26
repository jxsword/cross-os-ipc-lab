/*
 * apps/ipc_bench.c — M16: 往返时延基准（对齐 ubuntu S8 模式；IPC_LAB_ENABLE_BENCH）。
 *
 * 用法：ipc_bench [--quick] [--iters N]   （--quick=200 迭代，供 CI 冒烟；默认 2000）
 *
 * 四条往返链路（同进程双线程 ping-pong，每轮一次完整往返）：
 *   - mach_msg   ：双 port pair（send→server recv→server 回 send→main recv）
 *   - pipe       ：双管道（c2s/s2c，各 4 字节）
 *   - uds        ：socketpair stream（双向独立队列，天然无自读竞态）
 *   - shm+sem    ：匿名共享内存 + 双 named sem（go/done 握手，含调度切换）
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/posix_shm.h"

#include <mach/mach.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define BENCH_MSG_LEN 4
/* 4 字节回显载荷；带 NUL 终止（mach 路径按 strlen 发送，pipe/uds 按定长 4 写）。
 * CI 实证：2 字节 "B" 字面量按 4 写会越界读（ASan global-buffer-overflow）。 */
static const char BENCH_MSG[5] = { 'B', 'C', 'D', 'E', '\0' };

static void bench_report(const char *name, unsigned iters, uint64_t total_ms)
{
    double us = ((double)total_ms * 1000.0) / (double)iters;
    double ops = (total_ms > 0) ? ((double)iters * 1000.0) / (double)total_ms : 0.0;

    ipc_out("[BENCH] %-10s iters=%u total=%llu ms avg=%7.2f us/op %10.0f ops/s\n",
            name, iters, (unsigned long long)total_ms, us, ops);
}

/* --- mach_msg --- */
typedef struct {
    unsigned iters;
    mach_port_t srv_recv;
    mach_port_t srv_send;
} bench_mach_arg;

static void *bench_mach_echo(void *arg)
{
    bench_mach_arg *a = (bench_mach_arg *)arg;
    char buf[IPC_MACH_PAYLOAD_MAX];
    unsigned i;

    for (i = 0; i < a->iters; i++) {
        if (ipc_mach_recv_simple(a->srv_recv, buf, sizeof(buf), 30000) != 0) {
            break;
        }
        if (ipc_mach_send_simple(a->srv_send, BENCH_MSG, 30000) != 0) {
            break;
        }
    }
    return NULL;
}

static int bench_mach_msg(unsigned iters)
{
    mach_port_t recv_a = MACH_PORT_NULL;
    mach_port_t send_a = MACH_PORT_NULL;
    mach_port_t recv_b = MACH_PORT_NULL;
    mach_port_t send_b = MACH_PORT_NULL;
    bench_mach_arg arg;
    pthread_t th;
    char buf[IPC_MACH_PAYLOAD_MAX];
    uint64_t t0;
    unsigned i;

    if (ipc_mach_port_create_pair(&recv_a, &send_a) != 0 ||
        ipc_mach_port_create_pair(&recv_b, &send_b) != 0) {
        return 2;
    }
    arg.iters = iters;
    arg.srv_recv = recv_b;
    arg.srv_send = send_a;
    if (pthread_create(&th, NULL, bench_mach_echo, &arg) != 0) {
        return 2;
    }
    t0 = ipc_now_ms();
    for (i = 0; i < iters; i++) {
        if (ipc_mach_send_simple(send_b, BENCH_MSG, 30000) != 0 ||
            ipc_mach_recv_simple(recv_a, buf, sizeof(buf), 30000) != 0) {
            return 3;
        }
    }
    bench_report("mach_msg", iters, ipc_now_ms() - t0);
    pthread_join(th, NULL);
    mach_port_deallocate(mach_task_self(), recv_a);
    mach_port_deallocate(mach_task_self(), send_a);
    mach_port_deallocate(mach_task_self(), recv_b);
    mach_port_deallocate(mach_task_self(), send_b);
    return 0;
}

/* --- pipe / uds：4 字节定长回显 --- */
typedef struct {
    unsigned iters;
    int in_fd;  /* server 读端 */
    int out_fd; /* server 写端 */
} bench_fd_arg;

static void *bench_fd_echo(void *arg)
{
    bench_fd_arg *a = (bench_fd_arg *)arg;
    char buf[BENCH_MSG_LEN];
    unsigned i;

    for (i = 0; i < a->iters; i++) {
        if (ipc_read_full(a->in_fd, buf, sizeof(buf)) != 0) {
            break;
        }
        if (ipc_write_full(a->out_fd, buf, sizeof(buf)) != 0) {
            break;
        }
    }
    return NULL;
}

static int bench_pipe(unsigned iters)
{
    int c2s[2];
    int s2c[2];
    bench_fd_arg arg;
    pthread_t th;
    char buf[BENCH_MSG_LEN];
    uint64_t t0;
    unsigned i;

    if (pipe(c2s) != 0 || pipe(s2c) != 0) {
        return 2;
    }
    arg.iters = iters;
    arg.in_fd = c2s[0];
    arg.out_fd = s2c[1];
    if (pthread_create(&th, NULL, bench_fd_echo, &arg) != 0) {
        return 2;
    }
    t0 = ipc_now_ms();
    for (i = 0; i < iters; i++) {
        if (ipc_write_full(c2s[1], BENCH_MSG, BENCH_MSG_LEN) != 0 ||
            ipc_read_full(s2c[0], buf, sizeof(buf)) != 0) {
            return 3;
        }
    }
    bench_report("pipe", iters, ipc_now_ms() - t0);
    pthread_join(th, NULL);
    close(c2s[0]);
    close(c2s[1]);
    close(s2c[0]);
    close(s2c[1]);
    return 0;
}

static int bench_uds(unsigned iters)
{
    int sv[2];
    bench_fd_arg arg;
    pthread_t th;
    char buf[BENCH_MSG_LEN];
    uint64_t t0;
    unsigned i;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        return 2;
    }
    arg.iters = iters;
    arg.in_fd = sv[1];
    arg.out_fd = sv[1];
    if (pthread_create(&th, NULL, bench_fd_echo, &arg) != 0) {
        return 2;
    }
    t0 = ipc_now_ms();
    for (i = 0; i < iters; i++) {
        if (ipc_write_full(sv[0], BENCH_MSG, BENCH_MSG_LEN) != 0 ||
            ipc_read_full(sv[0], buf, sizeof(buf)) != 0) {
            return 3;
        }
    }
    bench_report("uds", iters, ipc_now_ms() - t0);
    pthread_join(th, NULL);
    close(sv[0]);
    close(sv[1]);
    return 0;
}

/* --- shm + named sem（go/done 握手） --- */
typedef struct {
    unsigned iters;
    sem_t *go;
    sem_t *done;
    char *shm;
} bench_shm_arg;

static void *bench_shm_echo(void *arg)
{
    bench_shm_arg *a = (bench_shm_arg *)arg;
    unsigned i;

    for (i = 0; i < a->iters; i++) {
        if (ipc_posix_sem_wait(a->go) != 0) {
            break;
        }
        a->shm[0] = 'B';
        if (ipc_posix_sem_post(a->done) != 0) {
            break;
        }
    }
    return NULL;
}

static int bench_shm_sem(unsigned iters)
{
    char go_name[128];
    char done_name[128];
    sem_t *go = NULL;
    sem_t *done = NULL;
    bench_shm_arg arg;
    pthread_t th;
    char *shm = NULL;
    uint64_t t0;
    unsigned i;

    shm = (char *)mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                       MAP_SHARED | MAP_ANON, -1, 0);
    if (shm == MAP_FAILED) {
        return 2;
    }
    if (ipc_posix_sem_create_unique(go_name, sizeof(go_name), "BenchGo", 0, &go) != 0 ||
        ipc_posix_sem_create_unique(done_name, sizeof(done_name), "BenchDone", 0, &done) != 0) {
        munmap(shm, 4096);
        return 2;
    }
    arg.iters = iters;
    arg.go = go;
    arg.done = done;
    arg.shm = shm;
    if (pthread_create(&th, NULL, bench_shm_echo, &arg) != 0) {
        return 2;
    }
    t0 = ipc_now_ms();
    for (i = 0; i < iters; i++) {
        shm[0] = 'A';
        if (ipc_posix_sem_post(go) != 0 || ipc_posix_sem_wait(done) != 0) {
            return 3;
        }
    }
    bench_report("shm+sem", iters, ipc_now_ms() - t0);
    pthread_join(th, NULL);
    ipc_posix_sem_close(go);
    ipc_posix_sem_unlink(go_name);
    ipc_posix_sem_close(done);
    ipc_posix_sem_unlink(done_name);
    munmap(shm, 4096);
    return 0;
}

int main(int argc, char **argv)
{
    unsigned iters = 2000;
    int rc;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--quick") == 0) {
            iters = 200;
        } else if (strcmp(argv[i], "--iters") == 0 && i + 1 < argc) {
            iters = (unsigned)atoi(argv[++i]);
        }
    }
    ipc_out("[BENCH] ipc_bench start: iters=%u\n", iters);

    rc = bench_mach_msg(iters);
    if (rc != 0) {
        ipc_out("[BENCH] mach_msg failed rc=%d\n", rc);
        return rc;
    }
    rc = bench_pipe(iters);
    if (rc != 0) {
        ipc_out("[BENCH] pipe failed rc=%d\n", rc);
        return rc;
    }
    rc = bench_uds(iters);
    if (rc != 0) {
        ipc_out("[BENCH] uds failed rc=%d\n", rc);
        return rc;
    }
    rc = bench_shm_sem(iters);
    if (rc != 0) {
        ipc_out("[BENCH] shm+sem failed rc=%d\n", rc);
        return rc;
    }
    ipc_out("[BENCH] ipc_bench done\n");
    return 0;
}
