/*
 * test_launchd.c — M13: launchd 生命周期强化（KeepAlive / ThrottleInterval / kickstart -k）。
 *
 * 覆盖：
 *   - KeepAlive=true + ThrottleInterval plist 由 launchd 接受并拉起常驻服务
 *   - launchctl print 解析服务 pid
 *   - launchctl kickstart -k 杀掉并重启服务（pid 变化 + 新连接 roundtrip 可用）
 *
 * 回退链：gui 域 bootstrap 失败 → IPC_SKIP(77)（同 M02）。
 * RUN_SERIAL（launchd 服务名全局命名空间）。
 * XPC handler 为 block（API 强制，同 M02 例外留档）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/xpc_service.h"

#include <errno.h>
#include <signal.h>
#include <string.h>
#include <xpc/xpc.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

static xpc_connection_t g_m13_peer;
static char g_dlog_path[IPC_LAB_PATH_MAX * 2]; /* daemon 里程碑日志（daemon+测试共用路径） */

static void m13_daemon_log(const char *msg)
{
    FILE *f = fopen(g_dlog_path, "a");

    if (f != NULL) {
        fprintf(f, "%d: %s\n", (int)getpid(), msg);
        fclose(f);
    }
}

static void m13_sig_handler(int sig)
{
    m13_daemon_log((sig == SIGTERM) ? "SIGTERM-received" :
                   (sig == SIGINT)  ? "SIGINT-received" : "SIGHUP-received");
    _exit(128 + sig);
}

static void m13_dump_daemon_log(void)
{
    FILE *f = fopen(g_dlog_path, "r");
    char line[256];

    if (f == NULL) {
        ipc_out("[M13-LOG] (no log file)\n");
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        ipc_out("[M13-LOG] %s", line);
    }
    fclose(f);
}

static void ipc_m13_peer_event(xpc_connection_t peer, xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
        return;
    }
    m13_daemon_log("ping-received");
    {
        /* XPC reply 正道：create_reply(原始请求) 构造（CI 实证普通 dict 回发不构成 reply） */
        xpc_object_t reply = xpc_dictionary_create_reply(event);

        if (reply != NULL) {
            xpc_dictionary_set_string(reply, "kind", "m13-ack");
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
            m13_daemon_log("ack-sent");
        }
    }
}

static void ipc_m13_listener_event(xpc_object_t event)
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_CONNECTION) {
        return;
    }
    m13_daemon_log("peer-accepted");
    g_m13_peer = (xpc_connection_t)xpc_retain(event);
    xpc_connection_set_event_handler(g_m13_peer, ^(xpc_object_t ev) {
        ipc_m13_peer_event(g_m13_peer, ev);
    });
    xpc_connection_resume(g_m13_peer);
}

/* 客户端一次 roundtrip：连接 → m13-ping → 期待 m13-ack。成功返回 0。 */
static int ipc_m13_roundtrip(const char *service)
{
    xpc_connection_t conn = ipc_xpc_create_client(service);
    xpc_object_t msg;
    xpc_object_t reply = NULL;
    int rc = 0;

    if (conn == NULL) {
        return -1;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
        (void)ev; /* 失效在重连场景无断言价值，no-op */
    });
    xpc_connection_resume(conn);
    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "kind", "m13-ping");
    if (ipc_xpc_send_with_reply(conn, msg, &reply, 10000) != 0 || reply == NULL) {
        rc = -2;
    } else {
        const char *k = xpc_dictionary_get_string(reply, "kind");

        if (k == NULL || strcmp(k, "m13-ack") != 0) {
            char *desc;

            rc = -3;
            ipc_out("[M13] reply kind=%s (expect m13-ack)\n", (k != NULL) ? k : "(null)");
            desc = xpc_copy_description(reply);
            if (desc != NULL) {
                ipc_out("[M13] reply desc=%s\n", desc);
                free(desc);
            }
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

/* 等待 pid 消失（ESRCH）或超时；0=消失，-1=超时。 */
static int ipc_m13_wait_pid_gone(pid_t pid, unsigned timeout_ms)
{
    uint64_t deadline = ipc_now_ms() + timeout_ms;

    while (ipc_now_ms() < deadline) {
        if (kill(pid, 0) == -1 && errno == ESRCH) {
            return 0;
        }
        {
            struct timespec ts = {0, 100 * 1000 * 1000};

            nanosleep(&ts, NULL);
        }
    }
    return -1;
}

static void test_launchd_keepalive_kickstart(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char plist[IPC_LAB_PATH_MAX];
    char service[128];
    char self[IPC_LAB_PATH_MAX];
    char errbuf[512];
    int unique;
    int rc;
    pid_t pid1 = -1;
    pid_t pid2 = -1;

    unique = (int)ipc_now_ms();
    snprintf(service, sizeof(service), "IPCLab.M13.%d.%d", (int)getpid(), unique);
    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "M13") == 0);
    snprintf(plist, sizeof(plist), "%s/com.jxsword.ipclab.m13.plist", dir);
    snprintf(g_dlog_path, sizeof(g_dlog_path), "%s/daemon.log", dir);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    /* ProgramArguments = [self, --child, launchd_daemon, service, log]；KeepAlive + 1s 节流 */
    IPC_ASSERT(ipc_xpc_write_launchd_plist_keepalive(plist, service, self, "--child",
                                                     "launchd_daemon", service,
                                                     g_dlog_path, 1, 1) == 0);

    rc = ipc_xpc_launchctl_bootstrap_gui(plist, errbuf, sizeof(errbuf));
    if (rc != 0) {
        ipc_delete_tree(dir);
        IPC_SKIP_FMT("launchctl bootstrap gui/$(id -u) failed: %s",
                     (errbuf[0] != 0) ? errbuf : ipc_format_last_errno());
    }

    /* KeepAlive 常驻：roundtrip（daemon 起动竞态以重试吸收，CI 实证） */
    {
        int attempt;

        for (attempt = 0; attempt < 3; attempt++) {
            rc = ipc_m13_roundtrip(service);
            if (rc == 0) {
                break;
            }
            {
                struct timespec ts = {1, 0};

                nanosleep(&ts, NULL);
            }
        }
    }
    if (rc != 0) {
        m13_dump_daemon_log();
    }
    IPC_ASSERT_MSG(rc == 0, "roundtrip#1 rc=%d", rc);

    IPC_ASSERT(ipc_xpc_launchctl_print_pid(service, &pid1) == 0);
    IPC_ASSERT_MSG(pid1 > 0, "pid1=%d", (int)pid1);

    /* kickstart -k：杀旧起新 */
    IPC_ASSERT(ipc_xpc_launchctl_kickstart_kill(service) == 0);
    IPC_ASSERT_MSG(ipc_m13_wait_pid_gone(pid1, 25000) == 0,
                   "old pid %d still alive after kickstart", (int)pid1);

    /* 新 pid 出现且不同（launchd 重启；ThrottleInterval=1s） */
    {
        uint64_t deadline = ipc_now_ms() + 20000;

        while (ipc_now_ms() < deadline) {
            if (ipc_xpc_launchctl_print_pid(service, &pid2) == 0 && pid2 > 0 &&
                pid2 != pid1) {
                break;
            }
            {
                struct timespec ts = {0, 200 * 1000 * 1000};

                nanosleep(&ts, NULL);
            }
        }
    }
    IPC_ASSERT_MSG(pid2 > 0 && pid2 != pid1, "pid1=%d pid2=%d (restart not observed)",
                   (int)pid1, (int)pid2);

    /* 重启后的服务可再次 roundtrip（ThrottleInterval=1s，重试吸收） */
    {
        int attempt;

        for (attempt = 0; attempt < 5; attempt++) {
            rc = ipc_m13_roundtrip(service);
            if (rc == 0) {
                break;
            }
            {
                struct timespec ts = {1, 0};

                nanosleep(&ts, NULL);
            }
        }
    }
    if (rc != 0) {
        m13_dump_daemon_log();
    }
    IPC_ASSERT_MSG(rc == 0, "roundtrip#2 rc=%d", rc);

    ipc_xpc_launchctl_bootout_gui(service);
    ipc_delete_tree(dir);
}

static const ipc_test_case g_cases[] = {
    {"launchd_keepalive_kickstart", test_launchd_keepalive_kickstart},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "launchd_daemon") == 0 && argc >= 5) {
        xpc_connection_t listener;

        snprintf(g_dlog_path, sizeof(g_dlog_path), "%s", argv[4]);
        signal(SIGTERM, m13_sig_handler);
        signal(SIGINT, m13_sig_handler);
        signal(SIGHUP, m13_sig_handler);
        m13_daemon_log("spawned");
        listener = ipc_xpc_create_listener(argv[3]);
        if (listener == NULL) {
            m13_daemon_log("listener-create-FAILED");
            return 2;
        }
        m13_daemon_log("listener-ok");
        xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
            ipc_m13_listener_event(event);
        });
        xpc_connection_resume(listener);
        m13_daemon_log("dispatch-entered");
        dispatch_main(); /* 常驻；launchd SIGTERM 结束 */
        return 0;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_launchd", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
