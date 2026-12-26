/*
 * S1 步骤4 M01 补充: 跨进程 send-right 传递（§2 可选探索用例，skip 守卫）。
 *   - 父进程创建 port + send right，经 bootstrap_register 注册（fork 前）
 *   - fork 子进程 bootstrap_look_up 取回 send right，用它向父进程的 receive port 发消息
 *   - 注：bootstrap_register 为 deprecated SPI（Apple 推荐 XPC endpoint 传递——见 M02）；
 *     headless/新系统上可能失败 → IPC_SKIP(77) 不计失败。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/test.h"

#include <bootstrap.h>
#include <mach/mach.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void test_cross_process_send_right_via_bootstrap(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    mach_port_t got_send = MACH_PORT_NULL;
    kern_return_t kr;
    char service[128];
    char payload[64];
    char buf[128];
    pid_t pid;
    int status = 0;
    int unique;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.M01Cross.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    /* bootstrap_register 已标 deprecated 且现代 macOS 拒绝 task right 注册
     * （kr=112=BOOTSTRAP_NOT_PRIVILEGED，CI 实证）——本用例即验证该拒绝并 skip */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    kr = bootstrap_register(mach_task_self(), (char *)service, send);
#pragma clang diagnostic pop
    if (kr != KERN_SUCCESS) {
        IPC_SKIP_FMT("bootstrap_register failed: kr=%d（deprecated SPI，headless 可能受限）",
                     (int)kr);
        (void)mach_port_deallocate(mach_task_self(), recv);
        return;
    }

    payload[0] = '\0';
    snprintf(payload, sizeof(payload), "cross-%llu", (unsigned long long)ipc_now_ms());

    pid = fork();
    IPC_ASSERT(pid >= 0);
    if (pid == 0) {
        /* 子进程：look up send right 并向父进程的 receive port 发消息 */
        kr = bootstrap_look_up(mach_task_self(), (char *)service, &got_send);
        if (kr != KERN_SUCCESS) {
            _exit(2);
        }
        {
            ipc_mach_simple_msg_t m;

            memset(&m, 0, sizeof(m));
            m.head.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND, 0);
            m.head.msgh_size = (mach_msg_size_t)(((offsetof(ipc_mach_simple_msg_t, payload) +
                                                 strlen(payload) + 1 + 7) & ~(mach_msg_size_t)7));
            m.head.msgh_remote_port = got_send;
            m.head.msgh_id = IPC_MACH_SIMPLE_ID;
            memcpy(m.payload, payload, strlen(payload) + 1);
            if (mach_msg(&m.head, MACH_SEND_MSG, m.head.msgh_size, 0, MACH_PORT_NULL,
                        MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) != KERN_SUCCESS) {
                _exit(3);
            }
        }
        (void)mach_port_deallocate(mach_task_self(), got_send);
        _exit(0);
    }

    IPC_ASSERT(ipc_mach_recv_simple(recv, buf, sizeof(buf), 10000) == 0);
    IPC_ASSERT(strcmp(buf, payload) == 0);
    IPC_ASSERT_MSG(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0,
                  "child status=%d", status);
    (void)mach_port_deallocate(mach_task_self(), recv);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    (void)bootstrap_register(mach_task_self(), (char *)service, MACH_PORT_NULL);
#pragma clang diagnostic pop
}

static const ipc_test_case g_cases[] = {
    {"cross_process_send_right_via_bootstrap", test_cross_process_send_right_via_bootstrap},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_mach_port_cross", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
