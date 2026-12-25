#ifndef IPC_LAB_PASTEBOARD_H
#define IPC_LAB_PASTEBOARD_H

/*
 * M15: Pasteboard C API（调研档 §5；Carbon HIToolbox，NSPasteboard 的 C 镜像）。
 * 私有唯一剪贴板（kPasteboardUnique）避免污染系统剪贴板与测试互扰。
 */

#include "ipc_lab/common.h"

#include <Carbon/Carbon.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* 创建私有唯一剪贴板。成功返回 0（noErr）。 */
int ipc_pb_create_unique(PasteboardRef *pb);

/* 写入 UTF-8 文本（先 Clear 再 PutItemFlavor）。成功返回 0。 */
int ipc_pb_write_text(PasteboardRef pb, const char *text);

/* 读取首个条目的 UTF-8 文本（NUL 结尾）。成功返回 0；无内容 -1。 */
int ipc_pb_read_text(PasteboardRef pb, char *buf, size_t cap);

/* 当前 change sequence（写后自增；用于验证写路径生效）。 */
unsigned long ipc_pb_sequence(PasteboardRef pb);

#endif /* IPC_LAB_PASTEBOARD_H */
