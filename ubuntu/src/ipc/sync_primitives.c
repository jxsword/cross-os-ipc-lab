#include "ipc_lab/sync_primitives.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

int ipc_sync_area_init(ipc_sync_area *area)
{
    if (area == NULL) {
        errno = EINVAL;
        return -1;
    }
    atomic_init(&area->futex_word, 0);
    area->counter = 0;

    pthread_mutexattr_t mattr;
    pthread_condattr_t cattr;
    if (pthread_mutexattr_init(&mattr) != 0) {
        return -1;
    }
    if (pthread_mutexattr_setpshared(&mattr, PTHREAD_PROCESS_SHARED) != 0) {
        pthread_mutexattr_destroy(&mattr);
        return -1;
    }
    int rc = pthread_mutex_init(&area->mutex, &mattr);
    pthread_mutexattr_destroy(&mattr);
    if (rc != 0) {
        errno = rc;
        return -1;
    }

    if (pthread_condattr_init(&cattr) != 0) {
        pthread_mutex_destroy(&area->mutex);
        return -1;
    }
    if (pthread_condattr_setpshared(&cattr, PTHREAD_PROCESS_SHARED) != 0) {
        pthread_condattr_destroy(&cattr);
        pthread_mutex_destroy(&area->mutex);
        return -1;
    }
    rc = pthread_cond_init(&area->cond, &cattr);
    pthread_condattr_destroy(&cattr);
    if (rc != 0) {
        pthread_mutex_destroy(&area->mutex);
        errno = rc;
        return -1;
    }
    return 0;
}

int ipc_sync_area_destroy(ipc_sync_area *area)
{
    if (area == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_cond_destroy(&area->cond);
    pthread_mutex_destroy(&area->mutex);
    return 0;
}

int ipc_sync_futex_wait(_Atomic int *word, int expected, int timeout_ms)
{
    if (word == NULL || timeout_ms < 0) {
        errno = EINVAL;
        return -1;
    }
    struct timespec ts;
    ts.tv_sec = timeout_ms / 1000;
    ts.tv_nsec = (long)(timeout_ms % 1000) * 1000000L;
    long r = syscall(SYS_futex, (int *)word, FUTEX_WAIT, expected, &ts, NULL, 0);
    return r == 0 ? 0 : -1;
}

int ipc_sync_futex_wake(_Atomic int *word, int count)
{
    if (word == NULL || count <= 0) {
        errno = EINVAL;
        return -1;
    }
    long r = syscall(SYS_futex, (int *)word, FUTEX_WAKE, count, NULL, NULL, 0);
    return r >= 0 ? (int)r : -1;
}

int ipc_sync_ofd_setlk(int fd, off_t start, off_t len, short type)
{
    struct flock fl;
    fl.l_type = type;
    fl.l_whence = SEEK_SET;
    fl.l_start = start;
    fl.l_len = len;
    fl.l_pid = 0;
    return fcntl(fd, F_OFD_SETLK, &fl);
}

int ipc_sync_flock_set(int fd, int op)
{
    return flock(fd, op);
}
