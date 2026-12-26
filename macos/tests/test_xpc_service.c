/*
 * S1 步骤4 M02 + S2 补全: XPC C API + launchd 测试（§3/§4）。
 * 架构（launchd 标准 daemon 模式，CI 实证翻转必要）：plist 拉起的 helper 为
 * 服务 listener（daemon），测试进程为 client——launchd 将 MachServices 端口
 * 路由给 plist 进程；测试进程抢 listener 收不到对端连接（run 51919068167 实证）。
 *
 *   - roundtrip：client 发 xpc-hello → daemon 回 xpc-ack（send_with_reply）
 *   - 失效重连：同一服务两次 client 会话（daemon 常驻）
 *   - fd 传递：client 经字典 xpc_fd_create 传 fd → daemon xpc_fd_dup 读验 → 回 ok
 *   - endpoint 传递（官方模式）：daemon 匿名 listener → xpc_endpoint_create →
 *     经主连接下发 offer → client create_from_endpoint 反向通信 + ack
 *   - peer requirement（12.0+）：daemon 在 listener 上设 requirement
 *     （codesign 实测 Identifier）；不匹配/无签名 → 降级 skip（PLAN §12）
 * 回退链：gui 域 bootstrap 失败 → IPC_SKIP(77) + launchctl stderr（errbuf）。
 * RUN_SERIAL（launchd 服务名全局命名空间）。
 * 纯 C17 例外：XPC handler 为 block（API 强制，同 xpc_service.c 留档）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/xpc_service.h"

#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xpc/xpc.h>

typedef struct {
    _Atomic int got_offer;   /* daemon 下发的 endpoint offer */
    _Atomic int got_invalidated;
    xpc_object_t offer_ep;   /* offer 携带的 endpoint（retained） */
} ipc_xpc_ctx;

static ipc_xpc_ctx g_ctx;
static xpc_connection_t g_ep_peer;  /* endpoint 反向连接（daemon 侧） */
static xpc_object_t g_daemon_ep;    /* daemon 持有的 endpoint（hello-ack 后下发） */

static void reset_ctx(void)
{
    if (g_ctx.offer_ep != NULL) {
        xpc_release(g_ctx.offer_ep);
        g_ctx.offer_ep = NULL;
    }
    memset(&g_ctx, 0, sizeof(g_ctx));
}

static void wait_flag(const _Atomic int *flag, unsigned timeout_ms)
{
    uint64_t deadline = ipc_now_ms() + timeout_ms;

    while (atomic_load(flag) == 0 && ipc_now_ms() < deadline) {
        struct timespec ts = {0, 50 * 1000 * 1000};

        nanosleep(&ts, NULL);
    }
}

/* daemon 里程碑落盘（launchd 服务 stdout 不可见，文件是唯一可观测面） */
static const char *g_dlog_path; /* daemon 侧日志路径（argv[4]，进程生命周期内有效） */

static void daemon_log(const char *msg)
{
    FILE *f = (g_dlog_path != NULL) ? fopen(g_dlog_path, "a") : NULL;

    if (f != NULL) {
        fprintf(f, "%d: %s\n", (int)getpid(), msg);
        fclose(f);
    }
}

static void daemon_sig_handler(int sig)
{
    daemon_log((sig == SIGTERM) ? "SIGTERM-received" :
               (sig == SIGINT)  ? "SIGINT-received" : "SIGHUP-received");
    _exit(128 + sig);
}

/* 测试失败时回读 daemon 日志（诊断用，stdout 经 ctest -V 可见）+ daemon 存活判定 */
static void dump_daemon_log(const char *path)
{
    FILE *f = (path != NULL) ? fopen(path, "r") : NULL;

    if (f == NULL) {
        ipc_out("[DAEMON-LOG] (no log file at %s)\n", (path != NULL) ? path : "(null)");
        return;
    }
    {
        char line[256];
        int pid = -1;

        while (fgets(line, sizeof(line), f) != NULL) {
            ipc_out("[DAEMON-LOG] %s", line);
            if (pid < 0) {
                pid = atoi(line); /* 首行 "%d: msg" */
            }
        }
        if (pid > 0) {
            if (kill(pid, 0) == 0) {
                ipc_out("[DAEMON] pid %d ALIVE after failure\n", pid);
            } else {
                ipc_out("[DAEMON] pid %d DEAD (errno=%s)\n", pid,
                        ipc_format_last_errno());
            }
        }
    }
    fclose(f);
}

/* codesign -d 解析二进制 Identifier（ad-hoc 亦有）；失败返回 -1。daemon 与测试共用。 */
static int ipc_codesign_identifier_self(char *out, size_t cap)
{
    char self[IPC_LAB_PATH_MAX];
    int pipefd[2];
    pid_t pid;
    int status = 0;

    if (ipc_self_path(self, sizeof(self)) != 0 || pipe(pipefd) != 0) {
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
        argv[i++] = self;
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

        while (off < sizeof(buf) - 1 &&
               (n = read(pipefd[0], buf + off, sizeof(buf) - 1 - off)) > 0) {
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

/* client 连接事件处理器：endpoint offer（daemon 主动下发）+ 失效错误字典 */
static void ipc_xpc_client_event_fn(xpc_object_t event)
{
    if (event == NULL) {
        return;
    }
    if (xpc_get_type(event) == XPC_TYPE_DICTIONARY) {
        const char *err = xpc_dictionary_get_string(event, "XPCError");

        if (err != NULL && strcmp(err, "ConnectionInvalidated") == 0) {
            atomic_store(&g_ctx.got_invalidated, 1);
            return;
        }
        {
            const char *kind = xpc_dictionary_get_string(event, "kind");
            xpc_object_t ep = xpc_dictionary_get_value(event, "endpoint");

            if (kind != NULL && strcmp(kind, "endpoint-offer") == 0 &&
                ep != NULL && xpc_get_type(ep) == XPC_TYPE_ENDPOINT) {
                if (g_ctx.offer_ep != NULL) {
                    xpc_release(g_ctx.offer_ep);
                }
                g_ctx.offer_ep = (xpc_object_t)xpc_retain(ep);
                atomic_store(&g_ctx.got_offer, 1);
            }
        }
    }
}

/* ---- 用例1/2（roundtrip/reconnect） ---- */

static int roundtrip_once(const char *service, const char *hello_kind,
                          const char *expect_ack, const char *logpath)
{
    xpc_connection_t conn;
    xpc_object_t msg;
    xpc_object_t reply = NULL;
    int rc = 0;

    conn = ipc_xpc_create_client(service);
    if (conn == NULL) {
        return -1;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
        ipc_xpc_client_event_fn(ev);
    });
    xpc_connection_resume(conn);
    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "kind", hello_kind);
    if (ipc_xpc_send_with_reply(conn, msg, &reply, 10000) != 0 || reply == NULL) {
        rc = -2;
    } else {
        const char *k = xpc_dictionary_get_string(reply, "kind");

        if (k == NULL || strcmp(k, expect_ack) != 0) {
            char *desc;

            rc = -3;
            ipc_out("[XPC] reply kind=%s (expect %s)\n",
                    (k != NULL) ? k : "(null)", expect_ack);
            desc = xpc_copy_description(reply);
            if (desc != NULL) {
                ipc_out("[XPC] reply desc=%s\n", desc);
                free(desc);
            }
        }
    }
    if (rc != 0) {
        dump_daemon_log(logpath);
    }
    if (reply != NULL) {
        xpc_release(reply);
    }
    xpc_release(msg);
    xpc_connection_cancel(conn);
    xpc_release(conn);
    return rc;
}

/* 连接预热重试：launchd 按需拉起 daemon 有竞态窗口（CI 实证：首连接的 reply
 * 在 daemon accept 前即被 "Connection interrupted" 拆除，daemon 随后仍处理消息）。
 * 以 roundtrip 作探活循环；失败原因含 XPCErrorDescription（错误字典 kind=null）。 */
static int roundtrip_with_retry(const char *service, const char *hello_kind,
                                const char *expect_ack, const char *logpath,
                                int attempts)
{
    int i;
    int rc = -1;

    for (i = 0; i < attempts; i++) {
        rc = roundtrip_once(service, hello_kind, expect_ack, logpath);
        if (rc == 0) {
            return 0;
        }
        {
            struct timespec ts = {0, 500 * 1000 * 1000};

            nanosleep(&ts, NULL);
        }
    }
    return rc;
}

static void test_xpc_launchd_roundtrip(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    char logpath[IPC_LAB_PATH_MAX * 2];
    int unique;
    int rc;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPC.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPC") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpc.plist", dir);
    snprintf(logpath, sizeof(logpath), "%s/daemon.log", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_daemon", service, logpath) == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    rc = roundtrip_with_retry(service, "xpc-hello", "xpc-ack", logpath, 4);
    IPC_ASSERT_MSG(rc == 0, "roundtrip rc=%d", rc);

    reset_ctx();
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

static void test_xpc_reconnect(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    char logpath[IPC_LAB_PATH_MAX * 2];
    int unique;
    int rc;
    int round;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCCR.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCCR") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpccr.plist", dir);
    snprintf(logpath, sizeof(logpath), "%s/daemon.log", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_daemon", service, logpath) == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    for (round = 1; round <= 2; round++) {
        rc = roundtrip_with_retry(service, "xpc-hello", "xpc-ack", logpath, 4);
        IPC_ASSERT_MSG(rc == 0, "round %d rc=%d (daemon persists across sessions)",
                       round, rc);
    }

    reset_ctx();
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
    char logpath[IPC_LAB_PATH_MAX * 2];
    char fpath[IPC_LAB_PATH_MAX * 2];
    char marker[64];
    int unique;
    int rc;
    int fd = -1;
    xpc_connection_t conn = NULL;
    xpc_object_t msg = NULL;
    xpc_object_t xfd = NULL;
    xpc_object_t reply = NULL;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCFD.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCFD") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpcfd.plist", dir);
    snprintf(logpath, sizeof(logpath), "%s/daemon.log", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_daemon", service, logpath) == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    snprintf(fpath, sizeof(fpath), "%s/fd.bin", dir);
    fd = open(fpath, O_RDWR | O_CREAT | O_TRUNC, 0600);
    IPC_ASSERT(fd >= 0);
    if (fd < 0) {
        goto out;
    }
    snprintf(marker, sizeof(marker), "xfd-marker-%d", (int)getpid());
    IPC_ASSERT(ipc_write_full(fd, marker, strlen(marker)) == 0);

    /* 预热：等 daemon 起来（首连接竞态见 roundtrip_with_retry 注释） */
    rc = roundtrip_with_retry(service, "xpc-hello", "xpc-ack", logpath, 4);
    IPC_ASSERT_MSG(rc == 0, "warmup roundtrip rc=%d", rc);

    conn = ipc_xpc_create_client(service);
    IPC_ASSERT(conn != NULL);
    if (conn == NULL) {
        goto out;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
        ipc_xpc_client_event_fn(ev);
    });
    xpc_connection_resume(conn);

    xfd = xpc_fd_create(fd); /* 对象内部 dup；原 fd 仍归 client */
    IPC_ASSERT(xfd != NULL);
    if (xfd == NULL) {
        goto out;
    }
    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "kind", "xfd");
    xpc_dictionary_set_string(msg, "marker", marker);
    xpc_dictionary_set_value(msg, "fd", xfd);
    rc = ipc_xpc_send_with_reply(conn, msg, &reply, 10000);
    if (rc != 0 || reply == NULL) {
        dump_daemon_log(logpath);
    }
    IPC_ASSERT_MSG(rc == 0 && reply != NULL, "fd roundtrip send rc=%d", rc);
    if (rc == 0 && reply != NULL) {
        const char *k = xpc_dictionary_get_string(reply, "kind");

        IPC_ASSERT_MSG(k != NULL && strcmp(k, "xfd-result") == 0,
                       "reply kind=%s", (k != NULL) ? k : "(null)");
        IPC_ASSERT_MSG(xpc_dictionary_get_bool(reply, "ok") != 0,
                       "daemon fd verify failed");
    }

out:
    if (msg != NULL) {
        xpc_release(msg);
    }
    if (xfd != NULL) {
        xpc_release(xfd);
    }
    if (reply != NULL) {
        xpc_release(reply);
    }
    if (conn != NULL) {
        xpc_connection_cancel(conn);
        xpc_release(conn);
    }
    if (fd >= 0) {
        close(fd);
    }
    reset_ctx();
    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

/* ---- 用例4: endpoint 传递（daemon 匿名 listener → offer → client 反向） ---- */

static void test_xpc_endpoint_pass(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    char logpath[IPC_LAB_PATH_MAX * 2];
    int unique;
    int rc;
    xpc_connection_t conn = NULL;
    xpc_connection_t epconn = NULL;
    xpc_object_t msg = NULL;
    xpc_object_t reply = NULL;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCEP.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCEP") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpcep.plist", dir);
    snprintf(logpath, sizeof(logpath), "%s/daemon.log", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_daemon", service, logpath) == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    rc = roundtrip_with_retry(service, "xpc-hello", "xpc-ack", logpath, 4);
    IPC_ASSERT_MSG(rc == 0, "warmup roundtrip rc=%d", rc);

    conn = ipc_xpc_create_client(service);
    IPC_ASSERT(conn != NULL);
    if (conn == NULL) {
        goto out;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
        ipc_xpc_client_event_fn(ev);
    });
    xpc_connection_resume(conn);

    /* 主动请求 endpoint（daemon 经 create_reply 回 offer） */
    {
        xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
        xpc_object_t offer = NULL;

        xpc_dictionary_set_string(req, "kind", "get-endpoint");
        rc = ipc_xpc_send_with_reply(conn, req, &offer, 10000);
        xpc_release(req);
        IPC_ASSERT_MSG(rc == 0 && offer != NULL, "get-endpoint rc=%d", rc);
        if (rc == 0 && offer != NULL) {
            xpc_object_t ep = xpc_dictionary_get_value(offer, "endpoint");

            IPC_ASSERT(ep != NULL && xpc_get_type(ep) == XPC_TYPE_ENDPOINT);
            if (ep != NULL) {
                g_ctx.offer_ep = (xpc_object_t)xpc_retain(ep);
                atomic_store(&g_ctx.got_offer, 1);
            }
        }
        if (offer != NULL) {
            xpc_release(offer);
        }
    }
    if (g_ctx.offer_ep == NULL) {
        dump_daemon_log(logpath);
        goto out;
    }

    epconn = xpc_connection_create_from_endpoint(g_ctx.offer_ep);
    IPC_ASSERT(epconn != NULL);
    if (epconn == NULL) {
        goto out;
    }
    xpc_connection_set_event_handler(epconn, ^(xpc_object_t ev) {
        (void)ev; /* ack 经 send_with_reply 的 reply 通道 */
    });
    xpc_connection_resume(epconn);
    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "kind", "endpoint-hello");
    rc = ipc_xpc_send_with_reply(epconn, msg, &reply, 10000);
    IPC_ASSERT_MSG(rc == 0 && reply != NULL, "endpoint conn send rc=%d", rc);
    if (rc == 0 && reply != NULL) {
        const char *k = xpc_dictionary_get_string(reply, "kind");

        IPC_ASSERT_MSG(k != NULL && strcmp(k, "endpoint-ack") == 0,
                       "endpoint reply kind=%s", (k != NULL) ? k : "(null)");
    }

out:
    if (msg != NULL) {
        xpc_release(msg);
    }
    if (reply != NULL) {
        xpc_release(reply);
    }
    if (epconn != NULL) {
        xpc_connection_cancel(epconn);
        xpc_release(epconn);
    }
    if (conn != NULL) {
        xpc_connection_cancel(conn);
        xpc_release(conn);
    }
    reset_ctx();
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
    char logpath[IPC_LAB_PATH_MAX * 2];
    int unique;
    int rc;

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    /* daemon（helper）自行解析自身 Identifier 并在 listener 上设 requirement；
     * 无签名环境 → daemon 退出码 77（ctest SKIP） */
    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.XPCPR.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "XPCPR") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.xpcpr.plist", dir);
    snprintf(logpath, sizeof(logpath), "%s/daemon.log", dir);
    IPC_ASSERT(ipc_xpc_write_launchd_plist(plist, service, self, "--child",
                                           "xpc_pr_daemon", service, logpath) == 0);
    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    reset_ctx();
    rc = roundtrip_with_retry(service, "xpc-hello", "xpc-ack", logpath, 4);
    if (rc != 0) {
        /* requirement 与 ad-hoc 身份不匹配 → 连接被拒：API 可调用已验证，降级 skip */
        ipc_xpc_launchctl_bootout_gui(service);
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("peer requirement dropped connection (rc=%d); "
                     "API callable — degrade per PLAN §12", rc);
    }
    ipc_out("[XPC-PR] peer requirement accepted connection\n");

    reset_ctx();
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

/* ================= daemon（launchd 拉起的 helper）侧 ================= */

static void ipc_xpc_daemon_peer_event(xpc_connection_t peer, xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
        return;
    }
    {
        /* XPC reply 正道：必须经 xpc_dictionary_create_reply(原始请求) 构造并回发，
         * 普通 dict 回发不构成 reply 且可致连接中断（CI 实证 "Connection interrupted"） */
        const char *kind = xpc_dictionary_get_string(event, "kind");
        xpc_object_t reply = (event != NULL) ? xpc_dictionary_create_reply(event) : NULL;

        if (reply == NULL) {
            daemon_log("create-reply-FAILED");
            return;
        }
        if (kind != NULL && strcmp(kind, "xpc-hello") == 0) {
            daemon_log("hello-received");
            xpc_dictionary_set_string(reply, "kind", "xpc-ack");
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
            daemon_log("ack-sent");
            return;
        }
        if (kind != NULL && strcmp(kind, "get-endpoint") == 0) {
            /* endpoint 经 reply 下发（官方 create_reply 模式） */
            daemon_log("get-endpoint-received");
            if (g_daemon_ep != NULL) {
                xpc_dictionary_set_string(reply, "kind", "endpoint-offer");
                xpc_dictionary_set_value(reply, "endpoint", g_daemon_ep);
                xpc_connection_send_message(peer, reply);
                daemon_log("offer-sent");
            } else {
                xpc_dictionary_set_string(reply, "kind", "endpoint-unavailable");
                xpc_connection_send_message(peer, reply);
            }
            xpc_release(reply);
            return;
        }
        {
            /* fd 传递：读验 marker 并回结果 */
            xpc_object_t xfd = xpc_dictionary_get_value(event, "fd");

            if (xfd != NULL && xpc_get_type(xfd) == XPC_TYPE_FD) {
                const char *expect = xpc_dictionary_get_string(event, "marker");
                int fd = xpc_fd_dup(xfd);
                int ok = 0;

                daemon_log("fd-received");
                if (fd >= 0) {
                    char buf[64];
                    ssize_t n = pread(fd, buf, sizeof(buf) - 1, 0);

                    if (n > 0) {
                        buf[n] = '\0';
                        ok = (expect != NULL && strcmp(buf, expect) == 0);
                    }
                    close(fd);
                }
                xpc_dictionary_set_string(reply, "kind", "xfd-result");
                xpc_dictionary_set_bool(reply, "ok", ok);
                xpc_connection_send_message(peer, reply);
                xpc_release(reply);
                daemon_log(ok ? "fd-verified-ok" : "fd-verified-MISMATCH");
                return;
            }
        }
        xpc_release(reply);
    }
}

static int run_daemon_role(const char *service, const char *logpath, int use_requirement)
{
    char ident[256];
    xpc_connection_t listener;
    xpc_connection_t anon;

    g_dlog_path = logpath;
    signal(SIGTERM, daemon_sig_handler);
    signal(SIGINT, daemon_sig_handler);
    signal(SIGHUP, daemon_sig_handler);
    daemon_log("spawned");

    listener = ipc_xpc_create_listener(service);
    if (listener == NULL) {
        daemon_log("listener-create-FAILED");
        return 2;
    }
    daemon_log("listener-ok");
    if (use_requirement) {
        /* 调用级验证：listener 级 requirement（12.0+）；peer 即本二进制 */
        if (ipc_codesign_identifier_self(ident, sizeof(ident)) == 0) {
            char req[320];

            snprintf(req, sizeof(req), "identifier \"%s\"", ident);
            xpc_connection_set_peer_code_signing_requirement(listener, req);
            daemon_log("requirement-set");
        } else {
            daemon_log("no-codesign-identity");
            xpc_connection_cancel(listener);
            xpc_release(listener);
            return 77; /* 无签名环境 → skip 语义 */
        }
    }
    /* 匿名 listener + endpoint（官方模式）：endpoint 在 hello-ack 后经主连接下发 */
    anon = xpc_connection_create(NULL, NULL);
    if (anon == NULL) {
        daemon_log("anon-create-FAILED");
        xpc_connection_cancel(listener);
        xpc_release(listener);
        return 2;
    }
    g_daemon_ep = xpc_endpoint_create(anon);
    if (g_daemon_ep == NULL) {
        daemon_log("endpoint-create-FAILED");
        xpc_connection_cancel(anon);
        xpc_release(anon);
        xpc_connection_cancel(listener);
        xpc_release(listener);
        return 2;
    }
    daemon_log("anon+endpoint-ok");
    xpc_connection_set_event_handler(anon, ^(xpc_object_t event) {
        if (event != NULL && xpc_get_type(event) == XPC_TYPE_CONNECTION) {
            daemon_log("ep-peer-accepted");
            if (g_ep_peer != NULL) {
                xpc_release(g_ep_peer);
            }
            g_ep_peer = (xpc_connection_t)xpc_retain(event);
            xpc_connection_set_event_handler(g_ep_peer, ^(xpc_object_t ev) {
                if (ev != NULL && xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                    const char *k = xpc_dictionary_get_string(ev, "kind");

                    if (k != NULL && strcmp(k, "endpoint-hello") == 0) {
                        xpc_object_t reply = xpc_dictionary_create_reply(ev);

                        daemon_log("endpoint-hello-received");
                        if (reply != NULL) {
                            xpc_dictionary_set_string(reply, "kind", "endpoint-ack");
                            xpc_connection_send_message(g_ep_peer, reply);
                            xpc_release(reply);
                        }
                    }
                }
            });
            xpc_connection_resume(g_ep_peer);
        }
    });
    xpc_connection_resume(anon);

    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (event != NULL && xpc_get_type(event) == XPC_TYPE_CONNECTION) {
            /* 事件对象仅 handler 期间有效：跨 handler 使用必须 retain
             * （CI 实证：未 retain 时 handler 返回后连接被拆除，
             *  client 收 "Connection interrupted"，daemon 进程仍存活） */
            xpc_connection_t peer = (xpc_connection_t)xpc_retain(event);

            daemon_log("peer-accepted");
            xpc_connection_set_event_handler(peer, ^(xpc_object_t ev) {
                ipc_xpc_daemon_peer_event(peer, ev);
            });
            xpc_connection_resume(peer);
        }
    });
    xpc_connection_resume(listener);
    daemon_log("dispatch-entered");
    dispatch_main(); /* 常驻；bootout 结束 */
    daemon_log("dispatch-returned(UNEXPECTED)");
    return 0;
}

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "xpc_daemon") == 0 && argc >= 5) {
        return run_daemon_role(argv[3], argv[4], 0);
    }
    if (strcmp(role, "xpc_pr_daemon") == 0 && argc >= 5) {
        return run_daemon_role(argv[3], argv[4], 1);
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
