#include "ipc_lab/xpc_service.h"

#include <dispatch/dispatch.h>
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
                               const char *helper_arg2)
{
    FILE *f = fopen(plist_path, "w");
    int n;

    if (f == NULL) {
        return -1;
    }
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
    fclose(f);
    return (n > 0) ? 0 : -1;
}

int ipc_xpc_launchctl_bootstrap_gui(const char *plist_path)
{
    pid_t pid = fork();
    int status = 0;

    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        char uid_str[32];
        char *argv[8];
        int i = 0;

        snprintf(uid_str, sizeof(uid_str), "%d", (int)geteuid());
        argv[i++] = "launchctl";
        argv[i++] = "bootstrap";
        argv[i++] = "gui";
        argv[i++] = uid_str;
        argv[i++] = (char *)plist_path;
        argv[i] = NULL;
        execvp("launchctl", argv);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0) {
        return -1;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return -1;
    }
    return 0;
}

void ipc_xpc_launchctl_bootout_gui(const char *service_name)
{
    pid_t pid = fork();
    int status = 0;

    if (pid < 0) {
        return;
    }
    if (pid == 0) {
        char uid_str[32];
        char *argv[8];
        int i = 0;

        snprintf(uid_str, sizeof(uid_str), "%d", (int)geteuid());
        argv[i++] = "launchctl";
        argv[i++] = "bootout";
        argv[i++] = "gui";
        argv[i++] = uid_str;
        argv[i++] = (char *)service_name;
        argv[i] = NULL;
        execvp("launchctl", argv);
        _exit(127);
    }
    (void)waitpid(pid, &status, 0);
}
