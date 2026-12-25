#ifndef IPC_LAB_CF_NOTIFY_H
#define IPC_LAB_CF_NOTIFY_H

/* M04: 分布式通知（调研档 §5；distnoted 守护进程）。 */

#include "ipc_lab/common.h"

#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* 注册观察者（observer 回调收到 notification + userInfo）。 */
void ipc_cfnd_add_observer(CFNotificationCenterRef center, const void *observer,
                           CFNotificationCallback callBack, CFStringRef name,
                           CFNotificationSuspensionBehavior suspensionBehavior);

/* 向所有进程广播具名通知（distnoted）。 */
void ipc_cfnd_post_notification(CFNotificationCenterRef center, CFStringRef name,
                                CFDictionaryRef userInfo);

#endif /* IPC_LAB_CF_NOTIFY_H */
