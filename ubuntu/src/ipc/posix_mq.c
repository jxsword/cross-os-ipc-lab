#include "ipc_lab/posix_mq.h"

#include <errno.h>

int ipc_posix_mq_open(const char *name, int oflag, mode_t mode,
                      const struct mq_attr *attr)
{
    mqd_t mq = mq_open(name, oflag, mode, attr);
    if (mq == (mqd_t)-1) {
        return -1;
    }
    return (int)mq;
}

int ipc_posix_mq_send(mqd_t mq, const char *data, size_t len, unsigned prio)
{
    return mq_send(mq, data, len, prio);
}

ssize_t ipc_posix_mq_timedreceive(mqd_t mq, char *buf, size_t cap,
                                  unsigned *prio, const struct timespec *abs_timeout)
{
    return mq_timedreceive(mq, buf, cap, prio, abs_timeout);
}

int ipc_posix_mq_notify(mqd_t mq, const struct sigevent *sevp)
{
    return mq_notify(mq, sevp);
}

int ipc_posix_mq_unlink(const char *name)
{
    return mq_unlink(name);
}
