#ifndef IPC_LAB_PIPE_FIFO_H
#define IPC_LAB_PIPE_FIFO_H

/* M05: 匿名管道与命名 FIFO（调研档 §6）。 */

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* 创建匿名管道；成功返回 0。 */
int ipc_pipe_create(int fds[2]);

/* 设置/清除 O_NONBLOCK；成功返回 0。 */
int ipc_fd_set_nonblocking(int fd, bool enable);

/* 创建命名 FIFO（mkfifo 0600）；已存在时返回 -1/EEXIST。 */
int ipc_fifo_create(const char *path);

/* 打开 FIFO 写端/读端（可选 O_NONBLOCK）；成功返回 fd。 */
int ipc_fifo_open_writer(const char *path, bool nonblock);
int ipc_fifo_open_reader(const char *path, bool nonblock);

#endif /* IPC_LAB_PIPE_FIFO_H */
