#ifndef IPC_LAB_AF_UNIX_IPC_H
#define IPC_LAB_AF_UNIX_IPC_H

/* M06: AF_UNIX stream/DGRAM、SCM_RIGHTS 传 fd、对端身份（调研档 §6）。 */

#include "ipc_lab/common.h"

#include <sys/un.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

int ipc_unix_socketpair_stream(int sv[2]);
int ipc_unix_socketpair_dgram(int sv[2]);

/* 绑定 path 并监听（stream）/ 仅绑定（dgram）；绑定前先尝试 unlink 残留文件。成功返回 fd。 */
int ipc_unix_listen_stream(const char *path, int backlog);
int ipc_unix_bind_dgram(const char *path);

int ipc_unix_accept(int lfd);
int ipc_unix_connect_stream(const char *path);

/* 向指定路径的 dgram socket 发送定长数据。 */
int ipc_unix_dgram_send_to(int fd, const char *path, const void *buf, size_t len);

/* SCM_RIGHTS：通过 stream socket 发送/接收一个 fd（每次一个）。 */
int ipc_unix_send_fd(int sock, int fd);
int ipc_unix_recv_fd(int sock, int *out_fd);

/* 对端身份：LOCAL_PEERPID（pid）+ LOCAL_PEERCRED（struct xucred：uid/gid）。
 * 注：macOS 无 LOCAL_PEEREID/struct unpcbid（FreeBSD 专属，SDK 26 头文件实证）——调研档问题 #2 证据。 */
int ipc_unix_peer_ids(int sock, pid_t *pid, uid_t *uid, gid_t *gid);

#endif /* IPC_LAB_AF_UNIX_IPC_H */
