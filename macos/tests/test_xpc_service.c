/*
 * S1 步骤4 M02: XPC C API + launchd 测试（§3/§4）。
 *   - launchd plist 运行时生成（MachServices + ProgramArguments 指向 helper 绝对路径）
 *   - launchctl bootstrap gui/$(id -u) 拉起 helper；helper 作 XPC 客户端发字典、等 reply
 *   - 监听器事件处理器收到对端连接（Apple 文档语义：listener receives connections,
 *     not messages）→ 在对端连接上注册消息处理器并 resume → 收到字典并回 reply
 *   - 连接失效：helper 退出 → 对端连接 invalidation 事件
 * 回退链：gui 域 bootstrap → IPC_SKIP(77) + 诊断日志（系统域需 sudo，headless 不可用）。
 * RUN_SERIAL（launchd 服务名全局命名空间）。
 * 纯 C17：XPC 回调为 C 函数指针，上下文经静态变量传递（无 ObjC block）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/xpc_service.h"

#include <string.h>
#include <xpc/xpc.h>

typedef struct {
    _Atomic int got_message;
    _Atomic int got_invalidated;
    char payload[64];
} ipc_xpc_ctx;

static ipc_xpc_ctx g_ctx;
static xpc_connection_t g_peer; /* 监听器收到的对端连接（静态上下文，测试流单连接） */

static void ipc_xpc_peer_event_fn(xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
        return;
    }
    /* 失效经错误字典送达（XPC_ERROR_KEY="XPCError"，值为 "ConnectionInvalidated"；
     * SDK 头未导出常量，用字面量） */
    {
        const char *err = xpc_dictionary_get_string(event, "XPCError");

        if (err != NULL && strcmp(err, "ConnectionInvalidated") == 0) {
            atomic_store(&g_ctx.got_invalidated, 1);
            return;
        }
    }
    {
        const char *kind = xpc_dictionary_get_string(event, "kind");

        if (kind != NULL) {
            snprintf(g_ctx.payload, sizeof(g_ctx.payload), "%s", kind);
        }
    }
    /* reply：xpc-ack（经对端连接发回 helper） */
    {
        xpc_object_t reply = xpc_dictionary_create(NULL, NULL, 0);

        if (reply != NULL) {
            xpc_dictionary_set_string(reply, "kind", "xpc-ack");
            xpc_connection_send_message(g_peer, reply);
            xpc_release(reply);
        }
    }
    atomic_store(&g_ctx.got_message, 1);
}

static void ipc_xpc_listener_event_fn(xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_CONNECTION) {
        return;
    }
    g_peer = (xpc_connection_t)xpc_retain(event);
    /* handler 类型为 block（XPC C API 强制）；块内转发纯 C 分发函数 */
    xpc_connection_set_event_handler(g_peer, ^(xpc_object_t ev) {
        ipc_xpc_peer_event_fn(ev);
    });
    xpc_connection_resume(g_peer);
}

static void test_xpc_launchd_roundtrip(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    int unique;
    int rc;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPC.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPC") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpc.plist", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    /* ProgramArguments = [self, --child, xpc_helper, service] */
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_helper") == 0);

    rc = ipc_xpc_launchctl_bootstrap_gui(plist);
    if (rc != 0) {
        IPC_SKIP_FMT("launchctl bootstrap gui/$(id -u) failed: %s",
                     ipc_format_last_errno());
    }

    memset(&g_ctx, 0, sizeof(g_ctx));
    g_peer = NULL;
    {
        xpc_connection_t listener = ipc_xpc_create_listener(service);

        IPC_ASSERT(listener != NULL);
        if (listener == NULL) {
            ipc_xpc_launchctl_bootout_gui(service);
            IPC_ASSERT(0 && "listener create failed");
            return;
        }
        xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
            ipc_xpc_listener_event_fn(event);
        });
        xpc_connection_resume(listener);

        /* helper 由 launchd 拉起；等消息到达（15s） */
        {
            uint64_t deadline = ipc_now_ms() + 15000;

            while (atomic_load(&g_ctx.got_message) == 0 && ipc_now_ms() < deadline) {
                struct timespec ts = {0, 100 * 1000 * 1000};

                nanosleep(&ts, NULL);
            }
        }
        IPC_ASSERT_MSG(atomic_load(&g_ctx.got_message) == 1,
                      "XPC message not received in 15s");
        IPC_ASSERT(strcmp(g_ctx.payload, "xpc-hello") == 0);

        /* helper 退出 → 对端连接 invalidation（10s） */
        {
            uint64_t deadline = ipc_now_ms() + 10000;

            while (atomic_load(&g_ctx.got_invalidated) == 0 && ipc_now_ms() < deadline) {
                struct timespec ts = {0, 100 * 1000 * 1000};

                nanosleep(&ts, NULL);
            }
        }
        IPC_ASSERT_MSG(atomic_load(&g_ctx.got_invalidated) == 1,
                      "invalidation not observed");

        if (g_peer != NULL) {
            xpc_release(g_peer);
            g_peer = NULL;
        }
        xpc_release(listener);
    }
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

static const ipc_test_case g_cases[] = {
    {"xpc_launchd_roundtrip", test_xpc_launchd_roundtrip},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "xpc_helper") == 0 && argc >= 4) {
        xpc_connection_t conn;
        xpc_object_t msg;
        xpc_object_t reply = NULL;
        int rc = 0;

        conn = ipc_xpc_create_client(argv[3]);
        if (conn == NULL) {
            return 2;
        }
        msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "kind", "xpc-hello");
        xpc_dictionary_set_string(msg, "from", "xpc-helper");
        if (ipc_xpc_send_with_reply(conn, msg, &reply, 10000) != 0 || reply == NULL) {
            rc = 3;
        } else {
            const char *kind = xpc_dictionary_get_string(reply, "kind");

            if (kind == NULL || strcmp(kind, "xpc-ack") != 0) {
                rc = 4;
            }
        }
        if (reply != NULL) {
            xpc_release(reply);
        }
        xpc_release(msg);
        xpc_connection_cancel(conn);
        return rc;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_xpc_service", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
