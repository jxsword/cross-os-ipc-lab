#include "ipc_lab/xpc_service.h"

#include <dispatch/dispatch.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * 偏离说明（纯 C17 例外）：XPC C API 的 handler 类型 xpc_handler_t 即 block
 * （Clang C 扩展：`void (^)(xpc_object_t)`），无函数指针路径；本文件是唯一使用
 * block 的编译单元（非 C++、非第三方库，Apple 系统框架 API 强制要求）。
 * 连接失效不经独立回调，而是经事件处理器以 XPC_ERROR_CONNECTION_INVALIDATED
 * 错误字典送达（不存在 xpc_connection_set_invalidated_handler）。
 */

/* 同步 reply 等待（静态持有 + 信号量，测试流单线程） */
static xpc_object_t g_reply_holder = NULL;
static dispatch_semaphore_t g_reply_sem = NULL;

static int ipc_xpc_launchctl_capture(const char **args, char *buf, size_t cap);

static void ipc_xpc_reply_handler(xpc_object_t reply)
{
    if (g_reply_holder != NULL) {
        xpc_release(g_reply_holder);
    }
    g_reply_holder = xpc_retain(reply);
    if (g_reply_sem != NULL) {
        dispatch_semaphore_signal(g_reply_sem);
    }
}

xpc_connection_t ipc_xpc_create_listener(const char *service_name)
{
    return xpc_connection_create_mach_service(service_name, NULL,
                                              XPC_CONNECTION_MACH_SERVICE_LISTENER);
}

xpc_connection_t ipc_xpc_create_client(const char *service_name)
{
    return xpc_connection_create_mach_service(service_name, NULL, 0);
}

int ipc_xpc_send_with_reply(xpc_connection_t conn, xpc_object_t message,
                            xpc_object_t *reply_out, unsigned timeout_ms)
{
    if (conn == NULL || message == NULL) {
        return -1;
    }
    g_reply_holder = NULL;
    if (g_reply_sem == NULL) {
        g_reply_sem = dispatch_semaphore_create(0);
        if (g_reply_sem == NULL) {
            return -1;
        }
    }
    xpc_connection_send_message_with_reply(conn, message, NULL,
                                           ^(xpc_object_t reply) {
                                               ipc_xpc_reply_handler(reply);
                                           });
    dispatch_semaphore_wait(g_reply_sem,
                           dispatch_time(DISPATCH_TIME_NOW, (int64_t)timeout_ms * 1000000));
    if (g_reply_holder != NULL && reply_out != NULL) {
        *reply_out = xpc_retain(g_reply_holder);
    }
    return (g_reply_holder != NULL) ? 0 : -1;
}

void ipc_xpc_set_event_handler(xpc_connection_t conn, xpc_handler_t handler)
{
    xpc_connection_set_event_handler(conn, handler);
}

int ipc_xpc_write_launchd_plist(const char *plist_path, const char *service_name,
                                const char *helper_arg0, const char *helper_arg1,
                                const char *helper_arg2, const char *helper_arg3)
{
    FILE *f = fopen(plist_path, "w");
    int n;

    if (f == NULL) {
        return -1;
    }
    if (helper_arg3 != NULL) {
        n = fprintf(f,
                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                    "<plist version=\"1.0\">\n"
                    "<dict>\n"
                    "  <key>Label</key>\n"
                    "  <string>%s</string>\n"
                    "  <key>MachServices</key>\n"
                    "  <dict>\n"
                    "    <key>%s</key>\n"
                    "    <true/>\n"
                    "  </dict>\n"
                    "  <key>ProgramArguments</key>\n"
                    "  <array>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "  </array>\n"
                    "</dict>\n"
                    "</plist>\n",
                    service_name, service_name,
                    helper_arg0, helper_arg1, helper_arg2, helper_arg3);
    } else {
        n = fprintf(f,
                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                    "<plist version=\"1.0\">\n"
                    "<dict>\n"
                    "  <key>Label</key>\n"
                    "  <string>%s</string>\n"
                    "  <key>MachServices</key>\n"
                    "  <dict>\n"
                    "    <key>%s</key>\n"
                    "    <true/>\n"
                    "  </dict>\n"
                    "  <key>ProgramArguments</key>\n"
                    "  <array>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "  </array>\n"
                    "</dict>\n"
                    "</plist>\n",
                    service_name, service_name, helper_arg0, helper_arg1, helper_arg2);
    }
    fclose(f);
    return (n > 0) ? 0 : -1;
}

int ipc_xpc_write_launchd_plist_keepalive(const char *plist_path, const char *service_name,
                                          const char *helper_arg0, const char *helper_arg1,
                                          const char *helper_arg2, const char *helper_arg3,
                                          int keep_alive, int throttle_sec)
{
    FILE *f = fopen(plist_path, "w");
    int n;

    if (f == NULL) {
        return -1;
    }
    if (helper_arg3 != NULL) {
        n = fprintf(f,
                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                    "<plist version=\"1.0\">\n"
                    "<dict>\n"
                    "  <key>Label</key>\n"
                    "  <string>%s</string>\n"
                    "  <key>MachServices</key>\n"
                    "  <dict>\n"
                    "    <key>%s</key>\n"
                    "    <true/>\n"
                    "  </dict>\n"
                    "  <key>KeepAlive</key>\n"
                    "  <%s/>\n"
                    "  <key>ThrottleInterval</key>\n"
                    "  <integer>%d</integer>\n"
                    "  <key>ProgramArguments</key>\n"
                    "  <array>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "  </array>\n"
                    "</dict>\n"
                    "</plist>\n",
                    service_name, service_name,
                    keep_alive ? "true" : "false", throttle_sec,
                    helper_arg0, helper_arg1, helper_arg2, helper_arg3);
    } else {
        n = fprintf(f,
                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                    "<plist version=\"1.0\">\n"
                    "<dict>\n"
                    "  <key>Label</key>\n"
                    "  <string>%s</string>\n"
                    "  <key>MachServices</key>\n"
                    "  <dict>\n"
                    "    <key>%s</key>\n"
                    "    <true/>\n"
                    "  </dict>\n"
                    "  <key>KeepAlive</key>\n"
                    "  <%s/>\n"
                    "  <key>ThrottleInterval</key>\n"
                    "  <integer>%d</integer>\n"
                    "  <key>ProgramArguments</key>\n"
                    "  <array>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "    <string>%s</string>\n"
                    "  </array>\n"
                    "</dict>\n"
                    "</plist>\n",
                    service_name, service_name,
                    keep_alive ? "true" : "false", throttle_sec,
                    helper_arg0, helper_arg1, helper_arg2);
    }
    fclose(f);
    return (n > 0) ? 0 : -1;
}

int ipc_xpc_launchctl_bootstrap_gui(const char *plist_path, char *errbuf, size_t cap)
{
    char uid_str[32];
    char target[64];
    const char *args[5];

    if (plist_path == NULL) {
        errno = EINVAL;
        return -1;
    }
    snprintf(uid_str, sizeof(uid_str), "%d", (int)geteuid());
    /* launchctl 现代语法：域与 uid 为单参数 "gui/<uid>"（拆开报 Unrecognized
     * target specifier——CI 实证，launchd 用例历史全程未真实执行的根因） */
    snprintf(target, sizeof(target), "gui/%s", uid_str);
    args[0] = "launchctl";
    args[1] = "bootstrap";
    args[2] = target;
    args[3] = (char *)plist_path;
    args[4] = NULL;
    return ipc_xpc_launchctl_capture(args, errbuf, cap);
}

void ipc_xpc_launchctl_bootout_gui(const char *service_name)
{
    char uid_str[32];
    char target[64];
    const char *args[5];

    if (service_name == NULL) {
        return;
    }
    snprintf(uid_str, sizeof(uid_str), "%d", (int)geteuid());
    snprintf(target, sizeof(target), "gui/%s", uid_str);
    args[0] = "launchctl";
    args[1] = "bootout";
    args[2] = target;
    args[3] = (char *)service_name;
    args[4] = NULL;
    (void)ipc_xpc_launchctl_capture(args, NULL, 0);
}

/* fork+exec launchctl，收集 stdout+stderr 到 buf（供 print/诊断解析）。 */
static int ipc_xpc_launchctl_capture(const char **args, char *buf, size_t cap)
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
        char *argv[8];
        int i = 0;

        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        while (args[i] != NULL && i < 7) {
            argv[i] = (char *)args[i];
            i++;
        }
        argv[i] = NULL;
        execvp("launchctl", argv);
        _exit(127);
    }
    close(pipefd[1]);
    if (buf != NULL && cap > 0) {
        size_t off = 0;
        ssize_t n;

        while (off < cap - 1 &&
               (n = read(pipefd[0], buf + off, cap - 1 - off)) > 0) {
            off += (size_t)n;
        }
        buf[off] = '\0';
    }
    close(pipefd[0]);
    if (waitpid(pid, &status, 0) < 0) {
        return -1;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return -1;
    }
    return 0;
}

int ipc_xpc_launchctl_kickstart_kill(const char *service_name)
{
    char uid_str[32];
    char target[256];
    const char *args[5];

    if (service_name == NULL) {
        errno = EINVAL;
        return -1;
    }
    snprintf(uid_str, sizeof(uid_str), "%d", (int)geteuid());
    snprintf(target, sizeof(target), "gui/%s/%s", uid_str, service_name);
    args[0] = "launchctl";
    args[1] = "kickstart";
    args[2] = "-k";
    args[3] = target;
    args[4] = NULL;
    return ipc_xpc_launchctl_capture(args, NULL, 0);
}

int ipc_xpc_launchctl_print_pid(const char *service_name, pid_t *out_pid)
{
    char uid_str[32];
    char target[256];
    const char *args[5];
    char buf[8192];
    const char *p;
    pid_t found;

    if (service_name == NULL || out_pid == NULL) {
        errno = EINVAL;
        return -1;
    }
    snprintf(uid_str, sizeof(uid_str), "%d", (int)geteuid());
    snprintf(target, sizeof(target), "gui/%s/%s", uid_str, service_name);
    args[0] = "launchctl";
    args[1] = "print";
    args[2] = target;
    args[3] = NULL;
    if (ipc_xpc_launchctl_capture(args, buf, sizeof(buf)) != 0) {
        return -1;
    }
    p = strstr(buf, "pid = ");
    if (p == NULL) {
        return -1;
    }
    found = (pid_t)atoi(p + 6);
    if (found <= 0) {
        return -1;
    }
    *out_pid = found;
    return 0;
}
