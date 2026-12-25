#ifndef IPC_LAB_APPLE_EVENTS_H
#define IPC_LAB_APPLE_EVENTS_H

/*
 * M14: Apple Events C API（调研档 §5；AESendMessage，CoreServices/AE）。
 * headless 路径：向自身进程发送 kAENoReply 事件，验证「构造 → 寻址 → 发送」链路；
 * 带回复的完整 handler 往返依赖事件循环（GUI 场景），CI 不可得则 skip 留档。
 */

#include "ipc_lab/common.h"

#include <ApplicationServices/ApplicationServices.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/*
 * 向自身进程（kCurrentProcess）发送 Apple Event（kAENoReply，默认超时）。
 * class_4cc/id_4cc 为 FourCC 例程标识（调用方保证为合法 4 字节，如 'ipcl'）。
 * 成功返回 0（noErr）；失败返回 OSErr 负值路径由调用方 skip/记录。
 */
int ipc_ae_send_self_nowait(unsigned class_4cc, unsigned id_4cc);

#endif /* IPC_LAB_APPLE_EVENTS_H */
