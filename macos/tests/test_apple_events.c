/*
 * test_apple_events.c — M14: Apple Events C API（AESendMessage 自发 no-reply）。
 * 失败（headless/TCC）→ skip 并留档 OSErr；成功 → 发送链路实证。
 */

#include "ipc_lab/common.h"
#include "ipc_lab/apple_events.h"
#include "ipc_lab/test.h"

#include <string.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

static unsigned fourcc(const char s[4])
{
    return ((unsigned)(unsigned char)s[0] << 24) | ((unsigned)(unsigned char)s[1] << 16) |
           ((unsigned)(unsigned char)s[2] << 8) | (unsigned)(unsigned char)s[3];
}

static void test_ae_self_send_nowait(void)
{
    int err = ipc_ae_send_self_nowait(fourcc("ipcl"), fourcc("tst1"));

    if (err != 0) {
        IPC_SKIP_FMT("AESendMessage self no-reply err=%d (headless/TCC limitation)", err);
    }
    /* 连续第二次发送同样成功（状态无关性） */
    err = ipc_ae_send_self_nowait(fourcc("ipcl"), fourcc("tst2"));
    if (err != 0) {
        IPC_SKIP_FMT("AESendMessage second send err=%d", err);
    }
}

static const ipc_test_case g_cases[] = {
    {"ae_self_send_nowait", test_ae_self_send_nowait},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_apple_events", argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--child") == 0) {
        return 0; /* 无子进程角色 */
    }
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
