#ifndef IPC_LAB_FILEPORT_H
#define IPC_LAB_FILEPORT_H

/*
 * M12: fileport fd↔port（调研档 §6「双栈并存，转换需显式 API」）。
 * <sys/fileport.h> 为 Apple SPI（非公开承诺），带 __has_include 守卫：
 * 头不存在时封装退化为 ENOSYS 存根，测试侧据此 IPC_SKIP。
 */

#include "ipc_lab/common.h"

#include <mach/mach.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* fd → 表示该打开文件描述的 send right。成功 0；失败 -1（errno 置位）。 */
int ipc_fileport_makeport(int fd, mach_port_t *out_port);

/* fileport send right → 新 fd（dup 语义，两 fd 共享文件偏移）。成功 0；失败 -1。 */
int ipc_fileport_makefd(mach_port_t port, int *out_fd);

#endif /* IPC_LAB_FILEPORT_H */
