#include "ipc_lab/sysv_shm.h"

union ipc_semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

int ipc_sysv_shm_create(size_t size)
{
    return shmget(IPC_PRIVATE, size, IPC_CREAT | 0600);
}

int ipc_sysv_shm_attach(int shmid, void **addr)
{
    void *p = shmat(shmid, NULL, 0);

    if (p == (void *)-1) {
        return -1;
    }
    *addr = p;
    return 0;
}

int ipc_sysv_shm_detach(const void *addr)
{
    return shmdt(addr);
}

int ipc_sysv_shm_destroy(int shmid)
{
    return shmctl(shmid, IPC_RMID, NULL);
}

int ipc_sysv_sem_create(int nsems)
{
    return semget(IPC_PRIVATE, nsems, IPC_CREAT | 0600);
}

int ipc_sysv_sem_set(int semid, int idx, int value)
{
    union ipc_semun arg;

    arg.val = value;
    return semctl(semid, idx, SETVAL, arg);
}

int ipc_sysv_sem_wait(int semid, int idx)
{
    struct sembuf sb;

    sb.sem_num = (unsigned short)idx;
    sb.sem_op = -1;
    sb.sem_flg = 0;
    for (;;) {
        if (semop(semid, &sb, 1) == 0) {
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        return -1;
    }
}

int ipc_sysv_sem_post(int semid, int idx)
{
    struct sembuf sb;

    sb.sem_num = (unsigned short)idx;
    sb.sem_op = 1;
    sb.sem_flg = 0;
    return semop(semid, &sb, 1);
}

int ipc_sysv_sem_destroy(int semid)
{
    return semctl(semid, 0, IPC_RMID);
}
