#ifndef IPC_LAB_POSIX_MQ_H
#define IPC_LAB_POSIX_MQ_H

#include <mqueue.h>
#include <stddef.h>
#include <sys/types.h>

int ipc_posix_mq_open(const char *name, int oflag, mode_t mode,
                      const struct mq_attr *attr);
int ipc_posix_mq_send(mqd_t mq, const char *data, size_t len, unsigned prio);
ssize_t ipc_posix_mq_timedreceive(mqd_t mq, char *buf, size_t cap,
                                  unsigned *prio, const struct timespec *abs_timeout);
int ipc_posix_mq_notify(mqd_t mq, const struct sigevent *sevp);
int ipc_posix_mq_unlink(const char *name);

#endif
