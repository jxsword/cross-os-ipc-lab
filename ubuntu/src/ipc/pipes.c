#include "ipc_lab/pipes.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

int ipc_pipe_open(int fds[2], int flags)
{
    return pipe2(fds, flags);
}

int ipc_fifo_create(const char *path, mode_t mode)
{
    (void)unlink(path);
    return mkfifo(path, mode);
}

ssize_t ipc_pipe_splice_probe(int fd_in, int fd_out)
{
    ssize_t n = splice(fd_in, NULL, fd_out, NULL, 64, SPLICE_F_NONBLOCK | SPLICE_F_MOVE);
    return n;
}
