#ifndef IPC_LAB_CF_MESSAGE_PORT_H
#define IPC_LAB_CF_MESSAGE_PORT_H

/* M03: CFMessagePort / CFMachPort（调研档 §5；具名注册在 macOS 无需 launchd plist）。 */

#include "ipc_lab/common.h"

#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* 创建本地具名 CFMessagePort；callback 返回 reply（CFDataRef）或 NULL。
 * info 为回调/失效回调的用户指针（库内包装为 CFMessagePortContext）。 */
CFMessagePortRef ipc_cfmp_create_local(CFStringRef name,
                                        CFMessagePortCallBack callout,
                                        void *info);

/* 创建远端 CFMessagePort（连接已注册的同名端口）。 */
CFMessagePortRef ipc_cfmp_create_remote(CFStringRef name);

/* 发送消息并同步等待 reply（毫秒超时）；返回 reply 的 bytesize 或负错误码。 */
SInt32 ipc_cfmp_send_request(CFMessagePortRef remote, SInt32 msgid,
                             CFDataRef data, CFTimeInterval timeout);

/* 注册 dispatch 队列（避免 RunLoop 依赖）。 */
void ipc_cfmp_set_queue(CFMessagePortRef port, dispatch_queue_t queue);

#endif /* IPC_LAB_CF_MESSAGE_PORT_H */
