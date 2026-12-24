#ifndef IPC_LAB_PIPES_H
#define IPC_LAB_PIPES_H

#include <stddef.h>
#include <sys/types.h>

int ipc_pipe_open(int fds[2], int flags);
int ipc_fifo_create(const char *path, mode_t mode);
ssize_t ipc_pipe_splice_probe(int fd_in, int fd_out);

#endif
