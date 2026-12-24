#ifndef IPC_LAB_SEMAPHORES_H
#define IPC_LAB_SEMAPHORES_H

#include <semaphore.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/sem.h>
#include <time.h>

int ipc_sem_sysv_create(int nsems);
int ipc_sem_sysv_op(int id, struct sembuf *ops, size_t nops);
int ipc_sem_sysv_timedop(int id, struct sembuf *ops, size_t nops,
                         const struct timespec *timeout);
int ipc_sem_sysv_getval(int id, int semnum);
int ipc_sem_sysv_remove(int id);

int ipc_sem_posix_named_create(const char *name, unsigned int value);
int ipc_sem_posix_timedwait(sem_t *sem, const struct timespec *abs_timeout);

int ipc_eventfd_create(unsigned int initval, int flags);
int ipc_eventfd_write(int fd, uint64_t value);
int ipc_eventfd_read(int fd, uint64_t *value);

int ipc_timerfd_create(int clockid, int flags);
int ipc_timerfd_set_relative_ns(int fd, long long nanosec);

#endif
