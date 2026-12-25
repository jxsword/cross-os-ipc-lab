/*
 * S1 步骤3 M09: kqueue 统一事件面测试（§6）。
 *   - EVFILT_READ：pipe / AF_UNIX socketpair 可读事件（含无数据超时、排空后归零）
 *   - EVFILT_MACHPORT：mach port 消息到达事件（随后 mach_msg 排空）
 *   - EVFILT_PROC：NOTE_EXIT 子进程退出事件（harness 拉起 sleep100 角色）
 *   - EVFILT_USER：NOTE_TRIGGER 自触发 + EV_CLEAR 语义
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/kqueue_ipc.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/pipe_fifo.h"
#include "ipc_lab/af_unix_ipc.h"
#include "ipc_lab/test.h"

#include <string.h>
#include <sys/socket.h>

static void test_kq_pipe_read_event(void)
{
    int kq = -1;
    int fds[2] = {-1, -1};
    struct kevent64_s ev;
    char buf[64];

    kq = ipc_kq_create();
    IPC_ASSERT(kq >= 0);
    if (kq < 0) {
        return;
    }
    IPC_ASSERT(ipc_pipe_create(fds) == 0);
    IPC_ASSERT(ipc_kq_add_fd(kq, fds[0]) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0); /* 无数据 → 超时 */
    IPC_ASSERT(ipc_write_full(fds[1], "evt", 3) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 5000) == 1);
    IPC_ASSERT(ev.filter == EVFILT_READ && ev.ident == (uint64_t)fds[0]);
    IPC_ASSERT(ev.data >= 3);
    IPC_ASSERT(ipc_read_full(fds[0], buf, 3) == 0);
    IPC_ASSERT(memcmp(buf, "evt", 3) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0); /* 排空后无事件 */
    close(fds[0]);
    close(fds[1]);
    close(kq);
}

static void test_kq_uds_read_event(void)
{
    int kq = -1;
    int sv[2] = {-1, -1};
    struct kevent64_s ev;
    char buf[64];

    kq = ipc_kq_create();
    IPC_ASSERT(kq >= 0);
    if (kq < 0) {
        return;
    }
    IPC_ASSERT(ipc_unix_socketpair_stream(sv) == 0);
    IPC_ASSERT(ipc_kq_add_fd(kq, sv[0]) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0);
    IPC_ASSERT(ipc_write_full(sv[1], "uds-evt", 7) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 5000) == 1);
    IPC_ASSERT(ev.filter == EVFILT_READ && ev.ident == (uint64_t)sv[0]);
    IPC_ASSERT(ev.data >= 7);
    IPC_ASSERT(ipc_read_full(sv[0], buf, 7) == 0);
    IPC_ASSERT(memcmp(buf, "uds-evt", 7) == 0);
    close(sv[0]);
    close(sv[1]);
    close(kq);
}

static void test_kq_machport_event(void)
{
    int kq = -1;
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    struct kevent64_s ev;
    ipc_mach_simple_msg_t msg;

    kq = ipc_kq_create();
    IPC_ASSERT(kq >= 0);
    if (kq < 0) {
        return;
    }
    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    /* 注册即给出接收缓冲：kevent64 代收模式（MACH_RCV_MSG + ext[0]/ext[1]） */
    memset(&msg, 0, sizeof(msg));
    IPC_ASSERT(ipc_kq_add_machport(kq, recv, &msg, sizeof(msg)) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0);
    IPC_ASSERT(ipc_mach_send_simple(send, "kq-mach", 5000) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 5000) == 1);
    IPC_ASSERT(ev.filter == EVFILT_MACHPORT && ev.ident == (uint64_t)recv);
    /* 诊断：fflags=交付结果（MACH_MSG_SUCCESS=0），ext[1]=cpout 消息大小 */
    ipc_out("[PROBE] kq-machport: fflags=0x%x ext0=%llu ext1=%llu data=%u msgh_size=%u\n",
            (unsigned)ev.fflags, (unsigned long long)ev.ext[0], (unsigned long long)ev.ext[1],
            (unsigned)ev.data, (unsigned)msg.head.msgh_size);
    /* 消息已由 kevent64 代收进注册缓冲，无需再 mach_msg */
    IPC_ASSERT_MSG(msg.head.msgh_id == IPC_MACH_SIMPLE_ID, "msgh_id=0x%x",
                   (unsigned)msg.head.msgh_id);
    msg.payload[IPC_MACH_PAYLOAD_MAX - 1] = '\0';
    IPC_ASSERT_MSG(strcmp(msg.payload, "kq-mach") == 0, "payload=%s", msg.payload);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0);
    close(kq);
}

static void test_kq_proc_exit_event(void)
{
    int kq = -1;
    char self[IPC_LAB_PATH_MAX];
    char *argv[4];
    ipc_child_process child;
    struct kevent64_s ev;
    int code = -1;

    kq = ipc_kq_create();
    IPC_ASSERT(kq >= 0);
    if (kq < 0) {
        return;
    }
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "sleep100";
    argv[3] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    IPC_ASSERT(ipc_kq_add_proc_exit(kq, child.pid) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 10000) == 1);
    IPC_ASSERT(ev.filter == EVFILT_PROC && ev.ident == (uint64_t)child.pid);
    IPC_ASSERT((ev.fflags & NOTE_EXIT) != 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d", code);
    close(kq);
}

static void test_kq_user_event(void)
{
    int kq = -1;
    struct kevent64_s ev;

    kq = ipc_kq_create();
    IPC_ASSERT(kq >= 0);
    if (kq < 0) {
        return;
    }
    /* 存储值 0x2A 经 NOTE_FFCOPY 写入内核；NOTE_TRIGGER 为输入命令位，不回传 */
    IPC_ASSERT(ipc_kq_add_user(kq, 77, 0x2A) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0);
    IPC_ASSERT(ipc_kq_trigger_user(kq, 77) == 0);
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 5000) == 1);
    IPC_ASSERT(ev.filter == EVFILT_USER && ev.ident == 77);
    IPC_ASSERT_MSG((ev.fflags & NOTE_FFLAGSMASK) == 0x2A, "fflags=0x%x", (unsigned)ev.fflags);
    /* EV_CLEAR：触发被消费后再次等待应超时 */
    IPC_ASSERT(ipc_kq_wait_event(kq, &ev, 100) == 0);
    close(kq);
}

static const ipc_test_case g_cases[] = {
    {"kq_pipe_read_event", test_kq_pipe_read_event},
    {"kq_uds_read_event", test_kq_uds_read_event},
    {"kq_machport_event", test_kq_machport_event},
    {"kq_proc_exit_event", test_kq_proc_exit_event},
    {"kq_user_event", test_kq_user_event},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    IPC_UNUSED(argc);
    (void)argv;

    if (strcmp(role, "sleep100") == 0) {
        struct timespec ts = {0, 100 * 1000 * 1000}; /* 100ms */

        nanosleep(&ts, NULL);
        return 0;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_kqueue_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
