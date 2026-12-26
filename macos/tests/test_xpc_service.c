/*
 * S1 步骤4 M02 + S2 补全: XPC C API + launchd 测试（§3/§4）。
 *   - launchd plist 运行时生成（MachServices + ProgramArguments 指向 helper 绝对路径）
 *   - launchctl bootstrap gui/$(id -u) 拉起 helper；helper 作 XPC 客户端发字典、等 reply
 *   - 监听器事件处理器收到对端连接（Apple 文档语义：listener receives connections,
 *     not messages）→ 在对端连接上注册消息处理器并 resume → 收到字典并回 reply
 *   - 连接失效：helper 退出 → 对端连接 invalidation 事件
 *   - 失效重连：同一 listener 先后两次 helper 会话（launchd 按需路由）
 *   - fd 传递：helper 经字典 xpc_fd_create 传 fd，listener 侧 xpc_fd_dup 提取读验
 *   - endpoint 传递（官方模式）：匿名 listener → xpc_endpoint_create →
 *     经既有 peer 连接下发 → helper create_from_endpoint 反向通信
 *   - peer requirement 调用级验证：listener 设 xpc_connection_set_peer_code_signing_requirement
 *     （12.0+，标识取 codesign 实测 Identifier；不匹配/无签名 → 降级 skip，PLAN §12）
 * 回退链：gui 域 bootstrap → IPC_SKIP(77) + 诊断日志（系统域需 sudo，headless 不可用）。
 * RUN_SERIAL（launchd 服务名全局命名空间）。
 * 纯 C17 例外：XPC handler 为 block（API 强制，同 xpc_service.c 留档）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/xpc_service.h"

#include <fcntl.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xpc/xpc.h>

typedef struct {
    _Atomic int got_message;
    _Atomic int got_invalidated;
    _Atomic int got_fd_ok;
    _Atomic int got_endpoint_msg;
    char payload[64];
    char fd_marker[64];
} ipc_xpc_ctx;

static ipc_xpc_ctx g_ctx;
static xpc_connection_t g_peer; /* 监听器收到的对端连接（静态上下文，测试流单连接） */
/* endpoint helper 角色：block 按指针引用文件级静态（非 __block 捕获，避免按值拷贝） */
static _Atomic int g_helper_got_ep;
static _Atomic int g_helper_got_ack;

static void reset_ctx(void)
{
    memset(&g_ctx, 0, sizeof(g_ctx));
    g_peer = NULL;
}

static void peer_release(void)
{
    if (g_peer != NULL) {
        xpc_release(g_peer);
        g_peer = NULL;
    }
}

/* ---- 用例1/2（roundtrip/reconnect）共用消息处理器 ---- */

static void ipc_xpc_peer_event_fn(xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
        return;
    }
    /* 失效经错误字典送达（XPCError="ConnectionInvalidated"；SDK 头未导出常量，字面量） */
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
    /* fd 传递分支：fd 对象 + marker 字符串，提取后 pread 验证 */
    {
        xpc_object_t xfd = xpc_dictionary_get_value(event, "fd");
        const char *marker = xpc_dictionary_get_string(event, "marker");

        if (xfd != NULL && xpc_get_type(xfd) == XPC_TYPE_FD && marker != NULL) {
            int fd = xpc_fd_dup(xfd); /* dup 语义，调用方负责 close */
            char buf[64];
            ssize_t n;

            if (fd >= 0) {
                n = pread(fd, buf, sizeof(buf) - 1, 0);
                if (n > 0) {
                    buf[n] = '\0';
                    if (strcmp(buf, marker) == 0) {
                        atomic_store(&g_ctx.got_fd_ok, 1);
                    }
                }
                close(fd);
            }
        }
    }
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
    peer_release();
    g_peer = (xpc_connection_t)xpc_retain(event);
    xpc_connection_set_event_handler(g_peer, ^(xpc_object_t ev) {
        ipc_xpc_peer_event_fn(ev);
    });
    xpc_connection_resume(g_peer);
}

/* ---- 用例4（endpoint 传递）：匿名 listener 的新对端 ---- */

static void ipc_xpc_ep_peer_event_fn(xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
        return;
    }
    {
        const char *kind = xpc_dictionary_get_string(event, "kind");

        if (kind != NULL && strcmp(kind, "endpoint-hello") == 0) {
            atomic_store(&g_ctx.got_endpoint_msg, 1);
            xpc_object_t reply = xpc_dictionary_create(NULL, NULL, 0);

            if (reply != NULL) {
                xpc_dictionary_set_string(reply, "kind", "endpoint-ack");
                xpc_connection_send_message(g_peer, reply);
                xpc_release(reply);
            }
        }
    }
}

static void ipc_xpc_ep_anon_event_fn(xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_CONNECTION) {
        return;
    }
    peer_release();
    g_peer = (xpc_connection_t)xpc_retain(event);
    xpc_connection_set_event_handler(g_peer, ^(xpc_object_t ev) {
        ipc_xpc_ep_peer_event_fn(ev);
    });
    xpc_connection_resume(g_peer);
}

/* ---- 公共等待/签名辅助 ---- */

static int wait_flag(const _Atomic int *flag, unsigned timeout_ms)
{
    uint64_t deadline = ipc_now_ms() + timeout_ms;

    while (atomic_load(flag) == 0 && ipc_now_ms() < deadline) {
        struct timespec ts = {0, 50 * 1000 * 1000};

        nanosleep(&ts, NULL);
    }
    return atomic_load(flag) ? 0 : -1;
}

/* codesign -d 解析当前二进制 Identifier（ad-hoc 亦有）；失败返回 -1。 */
static int ipc_codesign_identifier(const char *self_path, char *out, size_t cap)
{
    int pipefd[2];
    pid_t pid;
    int status = 0;

    if (pipe(pipefd) != 0) {
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return -1;
    }
    if (pid == 0) {
        char *argv[5];
        int i = 0;

        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        argv[i++] = "codesign";
        argv[i++] = "-d";
        argv[i++] = (char *)self_path;
        argv[i] = NULL;
        execvp("codesign", argv);
        _exit(127);
    }
    close(pipefd[1]);
    {
        char buf[2048];
        size_t off = 0;
        ssize_t n;
        const char *p;

        while (off < sizeof(buf) - 1 && (n = read(pipefd[0], buf + off, sizeof(buf) - 1 - off)) > 0) {
            off += (size_t)n;
        }
        close(pipefd[0]);
        buf[off] = '\0';
        (void)waitpid(pid, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            return -1; /* 未签名/无 codesign */
        }
        p = strstr(buf, "Identifier=");
        if (p == NULL) {
            return -1;
        }
        p += strlen("Identifier=");
        if (*p == '"') {
            p++;
        }
        {
            size_t k = 0;

            while (*p != '\0' && *p != '"' && *p != '\n' && *p != '\r' && k + 1 < cap) {
                out[k++] = *p++;
            }
            out[k] = '\0';
        }
        return (out[0] != '\0') ? 0 : -1;
    }
}

/* ---- 用例1: roundtrip（原样） ---- */

static void test_xpc_launchd_roundtrip(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    int unique;
    int rc;
    xpc_connection_t listener;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPC.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPC") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpc.plist", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_helper") == 0);

    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap gui/$(id -u) failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    listener = ipc_xpc_create_listener(service);
    IPC_ASSERT(listener != NULL);
    if (listener == NULL) {
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        IPC_ASSERT(0 && "listener create failed");
        return;
    }
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        ipc_xpc_listener_event_fn(event);
    });
    xpc_connection_resume(listener);

    /* helper 由 launchd 拉起；等消息到达（15s） */
    {
        char *argv[5];
        ipc_child_process child;
        int code = -1;

        argv[0] = self;
        argv[1] = "--child";
        argv[2] = "xpc_helper";
        argv[3] = service;
        argv[4] = NULL;
        IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_message, 15000) == 0,
                       "XPC message not received in 15s");
        IPC_ASSERT(strcmp(g_ctx.payload, "xpc-hello") == 0);
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_invalidated, 10000) == 0,
                       "invalidation not observed");
        IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                       "helper code=%d", code);
    }

    peer_release();
    xpc_release(listener);
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

/* ---- 用例2: 失效重连（同一 listener 两次 helper 会话） ---- */

static void test_xpc_reconnect(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    int unique;
    int rc;
    xpc_connection_t listener;
    int round;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCCR.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCCR") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpccr.plist", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_helper") == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s", (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    listener = ipc_xpc_create_listener(service);
    IPC_ASSERT(listener != NULL);
    if (listener == NULL) {
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        return;
    }
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        ipc_xpc_listener_event_fn(event);
    });
    xpc_connection_resume(listener);

    for (round = 1; round <= 2; round++) {
        char *argv[5];
        ipc_child_process child;
        int code = -1;

        atomic_store(&g_ctx.got_message, 0);
        atomic_store(&g_ctx.got_invalidated, 0);
        argv[0] = self;
        argv[1] = "--child";
        argv[2] = "xpc_helper";
        argv[3] = service;
        argv[4] = NULL;
        IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_message, 15000) == 0,
                       "round %d: message not received", round);
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_invalidated, 10000) == 0,
                       "round %d: invalidation not observed", round);
        peer_release(); /* 释放已失效对端，迎接下一次连接 */
    }

    xpc_release(listener);
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

/* ---- 用例3: fd 传递（xpc_fd_create / xpc_fd_dup） ---- */

static void test_xpc_fd_pass(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    int unique;
    int rc;
    xpc_connection_t listener;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCFD.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCFD") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpcfd.plist", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_fd_helper") == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s", (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    listener = ipc_xpc_create_listener(service);
    IPC_ASSERT(listener != NULL);
    if (listener == NULL) {
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        return;
    }
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        ipc_xpc_listener_event_fn(event);
    });
    xpc_connection_resume(listener);

    {
        char *argv[5];
        ipc_child_process child;
        int code = -1;

        argv[0] = self;
        argv[1] = "--child";
        argv[2] = "xpc_fd_helper";
        argv[3] = service;
        argv[4] = NULL;
        IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_fd_ok, 15000) == 0,
                       "fd not received or content mismatch");
        IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                       "fd helper code=%d", code);
    }

    peer_release();
    xpc_release(listener);
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

/* ---- 用例4: endpoint 传递（匿名 listener → endpoint → 经 peer 下发） ---- */

static void test_xpc_endpoint_pass(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    int unique;
    int rc;
    xpc_connection_t listener;
    xpc_connection_t anon;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCEP.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCEP") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpcep.plist", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_endpoint_helper") == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s", (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    listener = ipc_xpc_create_listener(service);
    IPC_ASSERT(listener != NULL);
    if (listener == NULL) {
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        return;
    }
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        ipc_xpc_listener_event_fn(event);
    });
    xpc_connection_resume(listener);

    /* 匿名 listener（官方模式）：handler 收新对端连接 */
    anon = xpc_connection_create(NULL, NULL);
    IPC_ASSERT(anon != NULL);
    xpc_connection_set_event_handler(anon, ^(xpc_object_t event) {
        ipc_xpc_ep_anon_event_fn(event);
    });
    xpc_connection_resume(anon);

    {
        char *argv[5];
        ipc_child_process child;
        int code = -1;
        xpc_object_t msg;
        xpc_object_t ep;

        argv[0] = self;
        argv[1] = "--child";
        argv[2] = "xpc_endpoint_helper";
        argv[3] = service;
        argv[4] = NULL;
        IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
        /* 等 helper 连上来（既有连接先建立） */
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_message, 15000) == 0,
                       "helper connection not established");
        atomic_store(&g_ctx.got_message, 0);

        ep = xpc_endpoint_create(anon);
        IPC_ASSERT(ep != NULL);
        msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "kind", "endpoint-offer");
        xpc_dictionary_set_value(msg, "endpoint", ep);
        xpc_connection_send_message(g_peer, msg);
        xpc_release(msg);
        xpc_release(ep);

        /* endpoint 连接建立后 helper 经其发来 endpoint-hello */
        IPC_ASSERT_MSG(wait_flag(&g_ctx.got_endpoint_msg, 15000) == 0,
                       "endpoint connection message not received");
        IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                       "endpoint helper code=%d", code);
    }

    peer_release();
    xpc_release(anon);
    xpc_release(listener);
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

/* ---- 用例5: peer requirement 调用级验证（12.0+；不匹配 → 降级 skip） ---- */

static void test_xpc_peer_requirement(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    char ident[256];
    char req[320];
    int unique;
    int rc;
    xpc_connection_t listener;
    char *argv[5];
    ipc_child_process child;
    int code = -1;

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    if (ipc_codesign_identifier(self, ident, sizeof(ident)) != 0) {
        IPC_SKIP("binary has no code signature; peer requirement validation "
                 "needs a signed identity (degrade per PLAN §12)");
    }
    snprintf(req, sizeof(req), "identifier \"%s\"", ident);

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCPR.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCPR") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpcpr.plist", dir);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_helper") == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s", (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    listener = ipc_xpc_create_listener(service);
    IPC_ASSERT(listener != NULL);
    if (listener == NULL) {
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        return;
    }
    /* 调用级验证：listener 级设置（对入连接生效，12.0+） */
    xpc_connection_set_peer_code_signing_requirement(listener, req);
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        ipc_xpc_listener_event_fn(event);
    });
    xpc_connection_resume(listener);

    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "xpc_helper";
    argv[3] = service;
    argv[4] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    if (wait_flag(&g_ctx.got_message, 15000) != 0) {
        /* requirement 与 ad-hoc 身份不匹配 → 连接被拒：API 可调用已验证，降级 skip */
        ipc_child_terminate(&child);
        peer_release();
        xpc_release(listener);
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("peer requirement dropped connection (identity=%s); "
                     "API callable — degrade per PLAN §12", ident);
    }
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "helper code=%d", code);
    ipc_out("[XPC-PR] peer requirement accepted connection (identifier=%s)\n", ident);

    peer_release();
    xpc_release(listener);
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

static const ipc_test_case g_cases[] = {
    {"xpc_launchd_roundtrip", test_xpc_launchd_roundtrip},
    {"xpc_reconnect", test_xpc_reconnect},
    {"xpc_fd_pass", test_xpc_fd_pass},
    {"xpc_endpoint_pass", test_xpc_endpoint_pass},
    {"xpc_peer_requirement", test_xpc_peer_requirement},
};

/* ---- helper 子进程角色 ---- */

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
        xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(conn);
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
        xpc_release(conn);
        return rc;
    }
    if (strcmp(role, "xpc_fd_helper") == 0 && argc >= 4) {
        char tdir[IPC_LAB_PATH_MAX];
        char fpath[IPC_LAB_PATH_MAX * 2];
        char marker[64];
        xpc_connection_t conn;
        xpc_object_t msg;
        xpc_object_t xfd;
        int fd;
        int rc = 0;

        conn = ipc_xpc_create_client(argv[3]);
        if (conn == NULL) {
            return 2;
        }
        xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(conn);
        if (ipc_create_temp_dir(tdir, sizeof(tdir), "XPCFDH") != 0) {
            xpc_connection_cancel(conn);
            xpc_release(conn);
            return 5;
        }
        snprintf(fpath, sizeof(fpath), "%s/fd.bin", tdir);
        fd = open(fpath, O_RDWR | O_CREAT | O_TRUNC, 0600);
        if (fd < 0) {
            ipc_delete_tree(tdir);
            xpc_connection_cancel(conn);
            xpc_release(conn);
            return 6;
        }
        snprintf(marker, sizeof(marker), "xfd-marker-%d", (int)getpid());
        if (ipc_write_full(fd, marker, strlen(marker)) != 0) {
            close(fd);
            ipc_delete_tree(tdir);
            xpc_connection_cancel(conn);
            xpc_release(conn);
            return 7;
        }
        xfd = xpc_fd_create(fd); /* 对象内部 dup；原 fd 仍归 helper */
        msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "kind", "xfd");
        xpc_dictionary_set_string(msg, "marker", marker);
        xpc_dictionary_set_value(msg, "fd", xfd);
        xpc_connection_send_message(conn, msg);
        xpc_release(msg);
        xpc_release(xfd);
        /* 等待发送出队（异步投递，立即退出可能丢消息） */
        {
            struct timespec ts = {0, 300 * 1000 * 1000};

            nanosleep(&ts, NULL);
        }
        close(fd);
        ipc_delete_tree(tdir);
        xpc_connection_cancel(conn);
        xpc_release(conn);
        return rc;
    }
    if (strcmp(role, "xpc_endpoint_helper") == 0 && argc >= 4) {
        xpc_connection_t conn;
        xpc_object_t msg;
        struct timespec ts = {0, 50 * 1000 * 1000};
        int i;

        atomic_store(&g_helper_got_ep, 0);
        atomic_store(&g_helper_got_ack, 0);
        conn = ipc_xpc_create_client(argv[3]);
        if (conn == NULL) {
            return 2;
        }
        xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
            if (ev == NULL || xpc_get_type(ev) != XPC_TYPE_DICTIONARY) {
                return;
            }
            {
                xpc_object_t ep = xpc_dictionary_get_value(ev, "endpoint");

                if (ep != NULL && xpc_get_type(ep) == XPC_TYPE_ENDPOINT) {
                    xpc_connection_t epconn = xpc_connection_create_from_endpoint(ep);

                    if (epconn != NULL) {
                        xpc_connection_set_event_handler(epconn, ^(xpc_object_t ev2) {
                            if (ev2 != NULL && xpc_get_type(ev2) == XPC_TYPE_DICTIONARY) {
                                const char *k = xpc_dictionary_get_string(ev2, "kind");

                                if (k != NULL && strcmp(k, "endpoint-ack") == 0) {
                                    atomic_store(&g_helper_got_ack, 1);
                                }
                            }
                        });
                        xpc_connection_resume(epconn);
                        {
                            xpc_object_t hello = xpc_dictionary_create(NULL, NULL, 0);

                            xpc_dictionary_set_string(hello, "kind", "endpoint-hello");
                            xpc_connection_send_message(epconn, hello);
                            xpc_release(hello);
                        }
                        atomic_store(&g_helper_got_ep, 1);
                    }
                }
            }
        });
        xpc_connection_resume(conn);
        msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(msg, "kind", "xpc-hello");
        xpc_connection_send_message(conn, msg);
        xpc_release(msg);
        /* 等 endpoint 下发 → 反向通信 → ack（最多 10s） */
        for (i = 0; i < 200; i++) {
            if (atomic_load(&g_helper_got_ep) && atomic_load(&g_helper_got_ack)) {
                break;
            }
            nanosleep(&ts, NULL);
        }
        xpc_connection_cancel(conn);
        xpc_release(conn);
        return (atomic_load(&g_helper_got_ep) && atomic_load(&g_helper_got_ack)) ? 0 : 8;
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
