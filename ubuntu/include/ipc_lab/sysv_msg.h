#ifndef IPC_LAB_SYSV_MSG_H
#define IPC_LAB_SYSV_MSG_H

#include <stddef.h>
#include <sys/types.h>

#define IPC_LAB_SYSV_MSG_TEXT_MAX 4096

struct ipc_sysv_msgbuf {
    long mtype;
    char mtext[IPC_LAB_SYSV_MSG_TEXT_MAX];
};

int ipc_sysv_msg_create(key_t key);
int ipc_sysv_msg_send(int id, long mtype, const void *data, size_t len, int flags);
ssize_t ipc_sysv_msg_recv(int id, long mtype, void *buf, size_t cap,
                          int flags, long *out_type);
int ipc_sysv_msg_remove(int id);

#endif
