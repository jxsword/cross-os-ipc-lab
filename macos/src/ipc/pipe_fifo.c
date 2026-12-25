#include "ipc_lab/pipe_fifo.h"

#include <fcntl.h>
#include <sys/stat.h>

int ipc_pipe_create(int fds[2])
{
    if (fds == NULL) {
        errno = EINVAL;
        return -1;
    }
    return pipe(fds);
}

int ipc_fd_set_nonblocking(int fd, bool enable)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags < 0) {
        return -1;
    }
    if (enable) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }
    return fcntl(fd, F_SETFL, flags);
}

int ipc_fifo_create(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }
    return mkfifo(path, 0600);
}

static int ipc_fifo_open(const char *path, int oflag_base, bool nonblock)
{
    int flags = oflag_base | (nonblock ? O_NONBLOCK : 0);

    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }
    return open(path, flags);
}

int ipc_fifo_open_writer(const char *path, bool nonblock)
{
    return ipc_fifo_open(path, O_WRONLY, nonblock);
}

int ipc_fifo_open_reader(const char *path, bool nonblock)
{
    return ipc_fifo_open(path, O_RDONLY, nonblock);
}
