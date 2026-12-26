#ifndef IPC_LAB_XPC_SERVICE_H
#define IPC_LAB_XPC_SERVICE_H

/* M02: XPC C API + launchd（调研档 §3/§4）。 */

#include "ipc_lab/common.h"

#include <xpc/xpc.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* 创建监听连接（launchd 服务；XPC_CONNECTION_MACH_SERVICE_LISTENER）。 */
xpc_connection_t ipc_xpc_create_listener(const char *service_name);

/* 创建客户端连接（同名 mach service）。 */
xpc_connection_t ipc_xpc_create_client(const char *service_name);

/* 发送字典消息并同步等 reply（超时 ms；reply 经出参带回）。 */
int ipc_xpc_send_with_reply(xpc_connection_t conn, xpc_object_t message,
                            xpc_object_t *reply_out, unsigned timeout_ms);

/* 注册事件处理器（block；失效经事件处理器以 XPC_ERROR_CONNECTION_INVALIDATED
 * 错误字典送达，无独立失效回调）。 */
void ipc_xpc_set_event_handler(xpc_connection_t conn, xpc_handler_t handler);

/* launchd plist 运行时生成（MachServices + ProgramArguments 指向 helper 绝对路径）。
 * helper_arg3 可为 NULL（省略）；角色需服务名时传之（CI 实证：缺服务名致 helper
 * argv[3]==NULL 退出 99，launchd 用例历史全程未真实执行的第二个根因）。 */
int ipc_xpc_write_launchd_plist(const char *plist_path, const char *service_name,
                                const char *helper_arg0, const char *helper_arg1,
                                const char *helper_arg2, const char *helper_arg3,
                                const char *helper_arg4);

/*
 * launchd plist 运行时生成（M13：生命周期强化）。
 * keep_alive != 0 → KeepAlive=true（进程退出即重启）；throttle_sec > 0 → ThrottleInterval。
 */
int ipc_xpc_write_launchd_plist_keepalive(const char *plist_path, const char *service_name,
                                          const char *helper_arg0, const char *helper_arg1,
                                          const char *helper_arg2, const char *helper_arg3,
                                          const char *helper_arg4,
                                          int keep_alive, int throttle_sec);

/* launchctl bootstrap gui/$(id -u)；成功返回 0。
 * errbuf 非空时捕获 launchctl 的 stdout+stderr（诊断 skip 原因，CI 实证镜像漂移）。 */
int ipc_xpc_launchctl_bootstrap_gui(const char *plist_path, char *errbuf, size_t cap);
/* launchctl bootout 清理（幂等，失败不视为错误）。 */
void ipc_xpc_launchctl_bootout_gui(const char *service_name);

/* launchctl kickstart -k gui/$(id -u)/<label>：杀掉并立即重启服务（M13）。 */
int ipc_xpc_launchctl_kickstart_kill(const char *service_name);

/* launchctl print gui/$(id -u)/<label> 解析当前服务 pid（M13）。失败返回 -1。 */
int ipc_xpc_launchctl_print_pid(const char *service_name, pid_t *out_pid);

#endif /* IPC_LAB_XPC_SERVICE_H */
