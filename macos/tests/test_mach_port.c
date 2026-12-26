/*
 * S1 步骤3 M01: Mach port / mach_msg 测试（单进程多线程全语义，§2）。
 *   - port 创建（receive + insert send）与内联消息多线程往返
 *   - OOL 数据（虚拟拷贝；接收侧读取后释放）
 *   - OOL port right 传递（COPY_SEND disposition → 接收方用该 right 通信）
 *   - qlimit 满队列：无超时发送 → MACH_SEND_Q_FULL；带超时 → MACH_SEND_TIMED_OUT
 *   - send-once + MACH_NOTIFY_DEAD_NAME 死名通知
 * 跨进程 send-right 传递用例排在 M02 之后（复用 launchd harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/test.h"

#include <pthread.h>
#include <string.h>

typedef struct {
    mach_port_t recv;
    int count;
    int failed;
} server_arg;

static void *server_thread(void *arg)
{
    server_arg *a = (server_arg *)arg;
    char buf[IPC_MACH_PAYLOAD_MAX];
    int i;

    for (i = 0; i < a->count; i++) {
        if (ipc_mach_recv_simple(a->recv, buf, sizeof(buf), 10000) != 0) {
            ipc_out("[SERVER] recv %d failed: %s\n", i, ipc_format_last_errno());
            a->failed++;
            return NULL;
        }
        if (strncmp(buf, "msg-", 4) != 0) {
            ipc_out("[SERVER] recv %d bad payload: %s\n", i, buf);
            a->failed++;
            return NULL;
        }
    }
    return NULL;
}

static void test_port_create_and_roundtrip_threads(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    server_arg sa;
    pthread_t th;
    char payload[64];
    int i;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    /* 默认 qlimit=5 远小于 100 条消息——主线程发送快于 server 排空，撞满队列会
     * MACH_SEND_TIMED_OUT；显式放宽队列上限（qlimit 上限 MACH_PORT_QLIMIT_MAX） */
    IPC_ASSERT(ipc_mach_port_set_qlimit(recv, 256) == 0);
    sa.recv = recv;
    sa.count = 100;
    sa.failed = 0;
    IPC_ASSERT(pthread_create(&th, NULL, server_thread, &sa) == 0);
    for (i = 0; i < sa.count; i++) {
        snprintf(payload, sizeof(payload), "msg-%d", i);
        /* 默认 qlimit=5，发送带超时兜底防无限阻塞（满队列 + NONE-timeout 会挂死，CI 实证） */
        IPC_ASSERT_MSG(ipc_mach_send_simple(send, payload, 5000) == 0,
                       "send %d failed: %s", i, ipc_format_last_errno());
    }
    IPC_ASSERT(pthread_join(th, NULL) == 0);
    IPC_ASSERT_MSG(sa.failed == 0, "server failed=%d", sa.failed);
}

static void test_ool_data_roundtrip(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    size_t len = (1u << 20); /* 1 MiB */
    unsigned char *src = malloc(len);
    unsigned char *got = NULL;
    size_t got_len = 0;
    size_t i;

    IPC_ASSERT(src != NULL);
    if (src == NULL) {
        return;
    }
    for (i = 0; i < len; i++) {
        src[i] = (unsigned char)(i ^ (unsigned char)0xC3);
    }
    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    /* 发送侧移交所有权：send 成功后 src 由 kernel 回收，不得再 free。 */
    IPC_ASSERT_MSG(ipc_mach_send_ool(send, src, len, 0) == 0,
                   "send_ool failed: %s", ipc_format_last_errno());
    src = NULL;
    IPC_ASSERT(ipc_mach_recv_ool(recv, (void **)&got, &got_len, 10000) == 0);
    IPC_ASSERT(got != NULL);
    IPC_ASSERT(got_len == len);
    if (got != NULL && got_len == len) {
        for (i = 0; i < len; i++) {
            if (got[i] != (unsigned char)(i ^ (unsigned char)0xC3)) {
                break;
            }
        }
        IPC_ASSERT(i == len);
    }
    ipc_mach_ool_release(got, got_len);
}

static void test_ool_port_pass(void)
{
    mach_port_t pa_r = MACH_PORT_NULL;
    mach_port_t pa_s = MACH_PORT_NULL;
    mach_port_t pb_r = MACH_PORT_NULL;
    mach_port_t pb_s = MACH_PORT_NULL;
    mach_port_t passed = MACH_PORT_NULL;
    mach_msg_type_name_t disp = 0;
    char buf[IPC_MACH_PAYLOAD_MAX];

    IPC_ASSERT(ipc_mach_port_create_pair(&pa_r, &pa_s) == 0);
    IPC_ASSERT(ipc_mach_port_create_pair(&pb_r, &pb_s) == 0);
    /* 经 PA 传 PB 的 send right（COPY_SEND） */
    IPC_ASSERT(ipc_mach_send_ool_port(pa_s, pb_s, MACH_MSG_TYPE_COPY_SEND, 0) == 0);
    IPC_ASSERT(ipc_mach_recv_ool_port(pa_r, &passed, &disp, 10000) == 0);
    IPC_ASSERT(passed != MACH_PORT_NULL);
    if (passed != MACH_PORT_NULL) {
        /* 用传来的 right 向 B 发消息，B 侧收到 */
        IPC_ASSERT(ipc_mach_send_simple(passed, "via-passed-right", 0) == 0);
        IPC_ASSERT(ipc_mach_recv_simple(pb_r, buf, sizeof(buf), 10000) == 0);
        IPC_ASSERT(strcmp(buf, "via-passed-right") == 0);
        IPC_ASSERT(mach_port_deallocate(mach_task_self(), passed) == KERN_SUCCESS);
    }
}

static void test_qlimit_q_full(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    char buf[IPC_MACH_PAYLOAD_MAX];

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    IPC_ASSERT(ipc_mach_port_set_qlimit(recv, 2) == 0);
    IPC_ASSERT(ipc_mach_send_simple(send, "q1", 5000) == 0);
    IPC_ASSERT(ipc_mach_send_simple(send, "q2", 5000) == 0);
    /* 满队列 + MACH_SEND_TIMEOUT：确定性行为（阻塞至超时 → MACH_SEND_TIMED_OUT）。
     * 注：macOS mach_msg 默认（MACH_MSG_TIMEOUT_NONE）满队列会无限阻塞——2026-12-25 CI 实证
     * （ctest 120s 超时被杀），故不做 NONE-timeout 满队列发送；MACH_SEND_Q_FULL /
     * MACH_SEND_WOULD_BLOCK 在 SDK 26 头文件中未定义（test_probes 探针实证），
     * 非阻塞等价路径只有 MACH_SEND_TIMEOUT。 */
    IPC_ASSERT_MSG(ipc_mach_send_simple(send, "q3", 100) < 0 && errno == MACH_SEND_TIMED_OUT,
                   "expected MACH_SEND_TIMED_OUT, got %s", ipc_format_last_errno());
    /* 排空后恢复可发 */
    IPC_ASSERT(ipc_mach_recv_simple(recv, buf, sizeof(buf), 10000) == 0);
    IPC_ASSERT(strcmp(buf, "q1") == 0);
    IPC_ASSERT(ipc_mach_recv_simple(recv, buf, sizeof(buf), 10000) == 0);
    IPC_ASSERT(strcmp(buf, "q2") == 0);
    IPC_ASSERT(ipc_mach_send_simple(send, "q4", 5000) == 0);
}

static void test_send_timeout_full(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    IPC_ASSERT(ipc_mach_port_set_qlimit(recv, 1) == 0);
    IPC_ASSERT(ipc_mach_send_simple(send, "t1", 5000) == 0);
    /* 满队列 + MACH_SEND_TIMEOUT：阻塞至超时返回 MACH_SEND_TIMED_OUT */
    IPC_ASSERT_MSG(ipc_mach_send_simple(send, "t2", 100) < 0 && errno == MACH_SEND_TIMED_OUT,
                   "expected MACH_SEND_TIMED_OUT, got %s", ipc_format_last_errno());
}

static void test_dead_name_notification(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    mach_port_t notify = MACH_PORT_NULL;
    mach_port_name_t dead = MACH_PORT_NULL;

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    IPC_ASSERT(ipc_mach_dead_name_arm(send, &notify) == 0);
    /* mach_port_destroy 已标 deprecated，此处为**有意使用**：一次释放该 name 的
     * 全部权利（receive+send）→ port 死亡 → 通知送达（deallocate 无此语义） */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    {
        kern_return_t kr = mach_port_destroy(mach_task_self(), recv);

        IPC_ASSERT_MSG(kr == KERN_SUCCESS, "destroy failed: kr=%d", (int)kr);
#pragma clang diagnostic pop
    }
    IPC_ASSERT_MSG(ipc_mach_dead_name_wait(notify, &dead, 5000) == 0,
                   "dead_name_wait failed: %s", ipc_format_last_errno());
    IPC_ASSERT_MSG(dead == (mach_port_name_t)send, "dead name=%u expect %u",
                   (unsigned)dead, (unsigned)send);
    /* notify 端口收到通知后状态特殊（send-once 已被消费），用 destroy 清理并断言 */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    {
        kern_return_t kr = mach_port_destroy(mach_task_self(), notify);

        IPC_ASSERT_MSG(kr == KERN_SUCCESS, "notify destroy kr=%d", (int)kr);
#pragma clang diagnostic pop
    }
}

static const ipc_test_case g_cases[] = {
    {"port_create_and_roundtrip_threads", test_port_create_and_roundtrip_threads},
    {"ool_data_roundtrip", test_ool_data_roundtrip},
    {"ool_port_pass", test_ool_port_pass},
    {"qlimit_q_full", test_qlimit_q_full},
    {"send_timeout_full", test_send_timeout_full},
    {"dead_name_notification", test_dead_name_notification},
};

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return 99; /* M01 全语义用例均在单进程多线程内完成 */
    }
    ipc_test_init("test_mach_port", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
