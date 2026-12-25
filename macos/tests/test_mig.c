/*
 * test_mig.c — M11: MIG 生成桩 client/server RPC。
 *
 * 覆盖：
 *   - mig 构建期生成桩可用：server 线程 mach_msg_server 分发 + client stub 往返
 *   - 空数组 / 1000 元素数组求和
 *   - 目标 port 失效时的错误返回（MACH_SEND_INVALID_DEST 家族）
 *
 * ServerPrefix/UserPrefix 见 src/advance/mig/ipc_mig.defs 注释。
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

#define IPC_MIG_BUF_SIZE 16384

static void *mig_server_thread(void *arg)
{
    mach_port_t recv = *(mach_port_t *)arg;

    /* 永不返回；进程退出时随线程终止。 */
    (void)mach_msg_server(ipc_mig_srv_ipc_lab_mig_server, IPC_MIG_BUF_SIZE, recv, 0);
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
    int data[5] = {1, 2, 3, 4, 5};
    int sum = -1;
    kern_return_t kr;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    start_server(recv, &th);

    kr = ipc_mig_cli_ping(send, data, 5, &sum);
    IPC_ASSERT_MSG(kr == KERN_SUCCESS, "kr=0x%x (%s)", (unsigned)kr, ipc_format_last_errno());
    IPC_ASSERT_MSG(sum == 15, "sum=%d expect 15", sum);

    /* 复用同一 server 连续多次调用（队列串行） */
    {
        int data2[3] = {10, 20, 30};

        kr = ipc_mig_cli_ping(send, data2, 3, &sum);
        IPC_ASSERT(kr == KERN_SUCCESS);
        IPC_ASSERT(sum == 60);
    }
}

static void test_mig_empty_and_large(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    pthread_t th;
    int large[1000];
    int sum = -1;
    kern_return_t kr;
    int i;

    for (i = 0; i < 1000; i++) {
        large[i] = i + 1;
    }
    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    start_server(recv, &th);

    kr = ipc_mig_cli_ping(send, large, 0, &sum);
    IPC_ASSERT_MSG(kr == KERN_SUCCESS, "empty kr=0x%x", (unsigned)kr);
    IPC_ASSERT_MSG(sum == 0, "empty sum=%d", sum);

    sum = -1;
    kr = ipc_mig_cli_ping(send, large, 1000, &sum);
    IPC_ASSERT_MSG(kr == KERN_SUCCESS, "large kr=0x%x", (unsigned)kr);
    IPC_ASSERT_MSG(sum == 500500, "large sum=%d expect 500500", sum);
}

static void test_mig_invalid_dest(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    int data[1] = {7};
    int sum = -1;
    kern_return_t kr;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    /* 双权利都销毁 → 名字失效，client stub 立即返回发送错误 */
    IPC_ASSERT(mach_port_destroy(mach_task_self(), recv) == KERN_SUCCESS);
    IPC_ASSERT(mach_port_destroy(mach_task_self(), send) == KERN_SUCCESS);

    kr = ipc_mig_cli_ping(send, data, 1, &sum);
    IPC_ASSERT_MSG(kr != KERN_SUCCESS, "send to destroyed port must fail");
    ipc_out("[MIG] invalid-dest kr=0x%x\n", (unsigned)kr);
}

static const ipc_test_case g_cases[] = {
    {"mig_roundtrip_sum", test_mig_roundtrip_sum},
    {"mig_empty_and_large", test_mig_empty_and_large},
    {"mig_invalid_dest", test_mig_invalid_dest},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_mig", argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--child") == 0) {
        return 0; /* 无子进程角色；保留分派形态 */
    }
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
