#ifndef IPC_LAB_UNIX_SOCKETS_H
#define IPC_LAB_UNIX_SOCKETS_H

#include <stddef.h>
#include <sys/socket.h>

int ipc_unix_socketpair(int type, int fds[2]);
int ipc_unix_bind_path(int fd, const char *path);
int ipc_unix_bind_abstract(int fd, const char *name, size_t name_len);
int ipc_unix_listen(int fd, int backlog);
int ipc_unix_accept4(int listen_fd);
int ipc_unix_set_passcred(int fd, int on);

#endif
