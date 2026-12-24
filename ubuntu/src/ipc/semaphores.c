#include "ipc_lab/semaphores.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <sys/sem.h>
#include <sys/timerfd.h>
#include <unistd.h>

int ipc_sem_sysv_create(int nsems)
{
    return semget(IPC_PRIVATE, nsems, IPC_CREAT | IPC_EXCL | 0600);
}

int ipc_sem_sysv_op(int id, struct sembuf *ops, size_t nops)
{
    return semop(id, ops, nops);
}

int ipc_sem_sysv_timedop(int id, struct sembuf *ops, size_t nops,
                         const struct timespec *timeout)
{
    return semtimedop(id, ops, nops, timeout);
}

int ipc_sem_sysv_getval(int id, int semnum)
{
    return semctl(id, semnum, GETVAL);
}

int ipc_sem_sysv_remove(int id)
{
    return semctl(id, 0, IPC_RMID);
}

int ipc_sem_posix_named_create(const char *name, unsigned int value)
{
    sem_t *s = sem_open(name, O_CREAT | O_EXCL, 0600, value);
    if (s == SEM_FAILED) {
        return -1;
    }
    int rc = sem_close(s);
    return rc;
}

int ipc_sem_posix_timedwait(sem_t *sem, const struct timespec *abs_timeout)
{
    return sem_timedwait(sem, abs_timeout);
}

int ipc_eventfd_create(unsigned int initval, int flags)
{
    return eventfd(initval, flags | EFD_CLOEXEC);
}

int ipc_eventfd_write(int fd, uint64_t value)
{
    return (int)write(fd, &value, sizeof(value));
}

int ipc_eventfd_read(int fd, uint64_t *value)
{
    if (value == NULL) {
        errno = EINVAL;
        return -1;
    }
    return (int)read(fd, value, sizeof(*value));
}

int ipc_timerfd_create(int clockid, int flags)
{
    return timerfd_create(clockid, flags | TFD_CLOEXEC);
}

int ipc_timerfd_set_relative_ns(int fd, long long nanosec)
{
    struct itimerspec its;
    its.it_interval.tv_sec = 0;
    its.it_interval.tv_nsec = 0;
    its.it_value.tv_sec = (time_t)(nanosec / 1000000000LL);
    its.it_value.tv_nsec = (long)(nanosec % 1000000000LL);
    return timerfd_settime(fd, 0, &its, NULL);
}
