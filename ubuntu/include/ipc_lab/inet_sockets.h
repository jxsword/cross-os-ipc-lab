#ifndef IPC_LAB_INET_SOCKETS_H
#define IPC_LAB_INET_SOCKETS_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

int ipc_inet_listen(int family, uint16_t *port_out);
int ipc_inet_connect(int family, uint16_t port);
int ipc_inet_send_frame(int fd, const void *data, size_t len);
ssize_t ipc_inet_recv_frame(int fd, void *buf, size_t cap);

#endif
