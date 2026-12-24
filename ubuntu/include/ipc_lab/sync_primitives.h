#ifndef IPC_LAB_SYNC_PRIMITIVES_H
#define IPC_LAB_SYNC_PRIMITIVES_H

#include <stdatomic.h>
#include <pthread.h>
#include <sys/types.h>

typedef struct {
    _Atomic int futex_word;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    int counter;
} ipc_sync_area;

int ipc_sync_area_init(ipc_sync_area *area);
int ipc_sync_area_destroy(ipc_sync_area *area);
int ipc_sync_futex_wait(_Atomic int *word, int expected, int timeout_ms);
int ipc_sync_futex_wake(_Atomic int *word, int count);
int ipc_sync_ofd_setlk(int fd, off_t start, off_t len, short type);
int ipc_sync_flock_set(int fd, int op);

#endif
