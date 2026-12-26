/*
 * test_mig.c — M11: MIG 生成桩 client/server RPC。
 *
 * 覆盖：
 *   - mig 构建期生成桩可用：server 线程 mach_msg_server 分发 + client stub 往返
 *   - 连续多次调用（队列串行）与多例程分发
 *   - 目标 port 失效时的错误返回（MACH_SEND_INVALID_DEST 家族）
 *
 * 例程均为 mig 内建类型（int）；数组/OOL 的 typedef 陷阱见 ipc_mig.defs 注释留档。
 */

#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/test.h"

#include "ipc_mig_user.h"
#include "ipc_mig_server.h"

#include <mach/mach.h>
#include <pthread.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define IPC_MIG_BUF_SIZE 4096

/*
 * 新式 mig（SDK 26 dump 实证）：分发 demux 函数名 = <subsystem>_server
 * （`boolean_t ipc_lab_mig_server(mach_msg_header_t*, mach_msg_header_t*)`，
 * 不带 ServerPrefix；前缀仅作用于例程名 ipc_mig_srv_*）。直接使用生成 demux。
 */
static void *mig_server_thread(void *arg)
{
    mach_port_t recv = *(mach_port_t *)arg;

    /* 永不返回；进程退出时随线程终止。 */
    (void)mach_msg_server(ipc_lab_mig_server, IPC_MIG_BUF_SIZE, recv, 0);
    return NULL;
}

static void start_server(mach_port_t recv, pthread_t *th)
{
    IPC_ASSERT(pthread_create(th, NULL, mig_server_thread, &recv) == 0);
    IPC_ASSERT(pthread_detach(*th) == 0);
}

static void test_mig_roundtrip_sum(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    pthread_t th;
    int sum = -1;
    int r = -1;
    kern_return_t kr;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    start_server(recv, &th);

    kr = ipc_mig_cli_ping(send, 2, 3, &sum);
    IPC_ASSERT_MSG(kr == KERN_SUCCESS, "kr=0x%x (%s)", (unsigned)kr, ipc_format_last_errno());
    IPC_ASSERT_MSG(sum == 5, "sum=%d expect 5", sum);

    /* 复用同一 server：连续调用与第二例程（多例程分发表） */
    kr = ipc_mig_cli_ping(send, 1000, -234, &sum);
    IPC_ASSERT(kr == KERN_SUCCESS);
    IPC_ASSERT(sum == 766);

    kr = ipc_mig_cli_twice(send, 21, &r);
    IPC_ASSERT(kr == KERN_SUCCESS);
    IPC_ASSERT(r == 42);
}

static void test_mig_invalid_dest(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    int sum = -1;
    kern_return_t kr;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    /* recv/send 为同名双权利：mach_port_destroy(recv) 一次销毁该名下全部权利
     * （S1 死名实证；再对 send destroy 会 KERN_INVALID_RIGHT，CI 实证）。
     * mach_port_destroy 已标 deprecated，此处为**有意使用**（deallocate 无此语义）。 */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    IPC_ASSERT(mach_port_destroy(mach_task_self(), recv) == KERN_SUCCESS);
#pragma clang diagnostic pop

    kr = ipc_mig_cli_ping(send, 1, 1, &sum);
    IPC_ASSERT_MSG(kr != KERN_SUCCESS, "send to destroyed port must fail");
    ipc_out("[MIG] invalid-dest kr=0x%x\n", (unsigned)kr);
}

static const ipc_test_case g_cases[] = {
    {"mig_roundtrip_sum", test_mig_roundtrip_sum},
    {"mig_invalid_dest", test_mig_invalid_dest},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_mig", argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--child") == 0) {
        return 0; /* 无子进程角色；保留分派形态 */
    }
#ifdef IPC_LAB_SANITIZE_ENABLED
    /* CI 实证（run 51902661594）：ASan 的 mach_msg 拦截与 mig client stub
     * 的合并 SEND+RCV mach_msg 死锁（挂点 [MIG] calling... 无返回）。
     * RPC 语义已在 Release job 全量验证；此处按 skip 守卫退出 77。 */
    ipc_test_skip_global("ASan mach_msg interception deadlocks mig combined send+rcv stub");
    return ipc_test_finish();
#endif
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
