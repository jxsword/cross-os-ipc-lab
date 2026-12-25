/*
 * S1 步骤2 M07: SysV 共享内存 + XSI 信号量测试（§6）。
 *   - shmget(IPC_PRIVATE)/shmat 双映射一致性 + IPC_RMID 清理
 *   - 跨进程 ping-pong：shmid/semid 经 argv 传子进程，XSI 信号量同步
 *   - XSI 信号量作互斥：两个子进程并发递增共享计数器，验证 == 2N
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/sysv_shm.h"
#include "ipc_lab/test.h"

#include <stdlib.h>
#include <string.h>

static void test_shm_create_attach_rw(void)
{
    int shmid = ipc_sysv_shm_create(4096);
    unsigned *a = NULL;
    unsigned *b = NULL;
    int i;

    IPC_ASSERT_MSG(shmid >= 0, "shmget failed: %s", ipc_format_last_errno());
    if (shmid < 0) {
        return;
    }
    IPC_ASSERT(ipc_sysv_shm_attach(shmid, (void **)&a) == 0);
    IPC_ASSERT(ipc_sysv_shm_attach(shmid, (void **)&b) == 0);
    if (a != NULL && b != NULL) {
        for (i = 0; i < 256; i++) {
            a[i] = (unsigned)(i * 2654435761u);
        }
        IPC_ASSERT(memcmp(a, b, 256 * sizeof(unsigned)) == 0);
    }
    IPC_ASSERT(ipc_sysv_shm_detach(a) == 0);
    IPC_ASSERT(ipc_sysv_shm_detach(b) == 0);
    IPC_ASSERT(ipc_sysv_shm_destroy(shmid) == 0);
}

static void test_shm_cross_process_pingpong(void)
{
    int shmid = ipc_sysv_shm_create(4096);
    int semid = ipc_sysv_sem_create(2);
    char *mem = NULL;
    char self[IPC_LAB_PATH_MAX];
    char shmidstr[16];
    char semidstr[16];
    char *argv[6];
    ipc_child_process child;
    int code = -1;

    if (shmid < 0 || semid < 0) {
        if (shmid >= 0) {
            ipc_sysv_shm_destroy(shmid);
        }
        if (semid >= 0) {
            ipc_sysv_sem_destroy(semid);
        }
        IPC_ASSERT(shmid >= 0 && semid >= 0);
        return;
    }
    IPC_ASSERT(ipc_sysv_shm_attach(shmid, (void **)&mem) == 0);
    IPC_ASSERT(ipc_sysv_sem_set(semid, 0, 0) == 0);
    IPC_ASSERT(ipc_sysv_sem_set(semid, 1, 0) == 0);
    snprintf(mem, 64, "ping-parent-%llu", (unsigned long long)ipc_now_ms());
    IPC_ASSERT(ipc_sysv_sem_post(semid, 0) == 0);

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    snprintf(shmidstr, sizeof(shmidstr), "%d", shmid);
    snprintf(semidstr, sizeof(semidstr), "%d", semid);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "sysv_worker";
    argv[3] = shmidstr;
    argv[4] = semidstr;
    argv[5] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    IPC_ASSERT(ipc_sysv_sem_wait(semid, 1) == 0);
    IPC_ASSERT(strncmp(mem, "pong-worker-", 12) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d errno=%s", code, ipc_format_last_errno());

    IPC_ASSERT(ipc_sysv_shm_detach(mem) == 0);
    IPC_ASSERT(ipc_sysv_shm_destroy(shmid) == 0);
    IPC_ASSERT(ipc_sysv_sem_destroy(semid) == 0);
}

static void test_sem_mutex_two_workers(void)
{
    int shmid = ipc_sysv_shm_create(4096);
    int semid = ipc_sysv_sem_create(1);
    long *mem = NULL;
    char self[IPC_LAB_PATH_MAX];
    char shmidstr[16];
    char semidstr[16];
    char iterstr[16];
    char *argv[7];
    ipc_child_process kids[2];
    int code = -1;
    int k;
    const int iters = 200;

    if (shmid < 0 || semid < 0) {
        if (shmid >= 0) {
            ipc_sysv_shm_destroy(shmid);
        }
        if (semid >= 0) {
            ipc_sysv_sem_destroy(semid);
        }
        IPC_ASSERT(shmid >= 0 && semid >= 0);
        return;
    }
    IPC_ASSERT(ipc_sysv_shm_attach(shmid, (void **)&mem) == 0);
    IPC_ASSERT(ipc_sysv_sem_set(semid, 0, 1) == 0); /* 互斥量初始可用 */
    if (mem != NULL) {
        *mem = 0;
    }

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    snprintf(shmidstr, sizeof(shmidstr), "%d", shmid);
    snprintf(semidstr, sizeof(semidstr), "%d", semid);
    snprintf(iterstr, sizeof(iterstr), "%d", iters);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "sysv_counter";
    argv[3] = shmidstr;
    argv[4] = semidstr;
    argv[5] = iterstr;
    argv[6] = NULL;
    for (k = 0; k < 2; k++) {
        IPC_ASSERT(ipc_child_spawn(NULL, argv, &kids[k]) == 0);
    }
    for (k = 0; k < 2; k++) {
        code = -1;
        IPC_ASSERT_MSG(ipc_child_wait(&kids[k], 30000, &code) == 0 && code == 0,
                       "worker %d code=%d errno=%s", k, code, ipc_format_last_errno());
    }
    IPC_ASSERT_MSG(mem != NULL && *mem == 2L * iters, "counter=%ld expect %d",
                   (mem != NULL) ? *mem : -1L, 2 * iters);

    IPC_ASSERT(ipc_sysv_shm_detach(mem) == 0);
    IPC_ASSERT(ipc_sysv_shm_destroy(shmid) == 0);
    IPC_ASSERT(ipc_sysv_sem_destroy(semid) == 0);
}

static const ipc_test_case g_cases[] = {
    {"shm_create_attach_rw", test_shm_create_attach_rw},
    {"shm_cross_process_pingpong", test_shm_cross_process_pingpong},
    {"sem_mutex_two_workers", test_sem_mutex_two_workers},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "sysv_worker") == 0 && argc >= 5) {
        int shmid = atoi(argv[3]);
        int semid = atoi(argv[4]);
        char *mem = NULL;
        int rc = 0;

        if (shmid < 0 || semid < 0) {
            return 2;
        }
        if (ipc_sysv_shm_attach(shmid, (void **)&mem) != 0) {
            return 3;
        }
        if (ipc_sysv_sem_wait(semid, 0) != 0) {
            ipc_sysv_shm_detach(mem);
            return 4;
        }
        if (strncmp(mem, "ping-", 5) != 0) {
            ipc_sysv_shm_detach(mem);
            return 5;
        }
        snprintf(mem, 64, "pong-worker-%d", (int)getpid());
        if (ipc_sysv_sem_post(semid, 1) != 0) {
            rc = 6;
        }
        ipc_sysv_shm_detach(mem);
        return rc;
    }
    if (strcmp(role, "sysv_counter") == 0 && argc >= 6) {
        int shmid = atoi(argv[3]);
        int semid = atoi(argv[4]);
        int iters = atoi(argv[5]);
        long *mem = NULL;
        int i;
        int rc = 0;

        if (shmid < 0 || semid < 0 || iters <= 0) {
            return 2;
        }
        if (ipc_sysv_shm_attach(shmid, (void **)&mem) != 0) {
            return 3;
        }
        for (i = 0; i < iters; i++) {
            if (ipc_sysv_sem_wait(semid, 0) != 0) {
                rc = 4;
                break;
            }
            (*mem)++;
            if (ipc_sysv_sem_post(semid, 0) != 0) {
                rc = 5;
                break;
            }
        }
        ipc_sysv_shm_detach(mem);
        return rc;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_sysv_shm", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
