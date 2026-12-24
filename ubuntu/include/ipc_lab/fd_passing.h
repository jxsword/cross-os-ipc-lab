#ifndef IPC_LAB_FD_PASSING_H
#define IPC_LAB_FD_PASSING_H

#include <stddef.h>
#include <sys/socket.h>
#include <sys/types.h>

int ipc_fd_send(int sock, int fd_to_send, const void *data, size_t len);
int ipc_fd_send_two(int sock, int fd1, int fd2, const void *data, size_t len);

/* Receive with configurable ancillary buffer (used for MSG_CTRUNC test).
 * Returns byte count (>=0) or -1 on error. *out_msgflags holds recvmsg msg_flags. */
ssize_t ipc_fd_recv(int sock, int *received_fds, int max_fds, int *out_count,
                    void *data, size_t data_cap, int *out_msgflags);
ssize_t ipc_fd_recv_with_cmsg_cap(int sock, int *received_fds, int max_fds,
                                  int *out_count, void *data, size_t data_cap,
                                  int *out_msgflags, size_t cmsg_cap);

int ipc_creds_send(int sock, pid_t pid, uid_t uid, gid_t gid);
int ipc_creds_recv(int sock, struct ucred *out);
int ipc_peer_cred(int sock, struct ucred *out);

#endif
