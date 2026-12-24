#include "ipc_lab/sysv_msg.h"

#include <errno.h>
#include <string.h>
#include <sys/msg.h>

int ipc_sysv_msg_create(key_t key)
{
    return msgget(key, IPC_CREAT | IPC_EXCL | 0600);
}

int ipc_sysv_msg_send(int id, long mtype, const void *data, size_t len, int flags)
{
    if (len > IPC_LAB_SYSV_MSG_TEXT_MAX) {
        errno = EMSGSIZE;
        return -1;
    }
    struct ipc_sysv_msgbuf buf;
    memset(&buf, 0, sizeof(buf));
    buf.mtype = mtype;
    memcpy(buf.mtext, data, len);
    return msgsnd(id, &buf, len, flags);
}

ssize_t ipc_sysv_msg_recv(int id, long mtype, void *buf, size_t cap,
                          int flags, long *out_type)
{
    if (cap + sizeof(long) > sizeof(struct ipc_sysv_msgbuf)) {
        errno = EMSGSIZE;
        return -1;
    }
    struct ipc_sysv_msgbuf m;
    memset(&m, 0, sizeof(m));
    ssize_t n = msgrcv(id, &m, cap, mtype, flags);
    if (n < 0) {
        return -1;
    }
    memcpy(buf, m.mtext, (size_t)n);
    if (out_type != NULL) {
        *out_type = m.mtype;
    }
    return n;
}

int ipc_sysv_msg_remove(int id)
{
    return msgctl(id, IPC_RMID, NULL);
}
