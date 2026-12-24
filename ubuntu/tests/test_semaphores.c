#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/semaphores.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/sem.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

/* glibc does not define union semun; POSIX <sys/sem.h> leaves it to the caller. */
union ipc_lab_semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

static struct timespec abs_timeout_ms(int ms)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    return ts;
}

static int child_sem_undo(int semid)
{
    struct sembuf op = { .sem_num = 0, .sem_op = -1, .sem_flg = SEM_UNDO };
    return semop(semid, &op, 1) == 0 ? 0 : 10;
}

static int child_sem_wake(int semid)
{
    ipc_lab_sleep_ms(40);
    struct sembuf op = { .sem_num = 0, .sem_op = 1, .sem_flg = 0 };
    return semop(semid, &op, 1) == 0 ? 0 : 20;
}

static int child_posix_post(const char *name)
{
    sem_t *s = sem_open(name, O_RDWR);
    if (s == SEM_FAILED) {
        return 30;
    }
    int rc = (sem_post(s) == 0 && sem_post(s) == 0) ? 0 : 31;
    sem_close(s);
    return rc;
}

static int child_eventfd_sem(int fd)
{
    uint64_t v = 0;
    for (int i = 0; i < 3; ++i) {
        if (ipc_eventfd_read(fd, &v) != 8 || v != 1) {
            return 40;
        }
    }
    if (ipc_eventfd_read(fd, &v) != -1 || errno != EAGAIN) {
        return 41;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "undo") == 0) {
            int id; ipc_lab_parse_int(argv[3], &id); return child_sem_undo(id);
        }
        if (strcmp(argv[2], "wake") == 0) {
            int id; ipc_lab_parse_int(argv[3], &id); return child_sem_wake(id);
        }
        if (strcmp(argv[2], "post") == 0) return child_posix_post(argv[3]);
        if (strcmp(argv[2], "efd") == 0) {
            int fd; ipc_lab_parse_int(argv[3], &fd); return child_eventfd_sem(fd);
        }
        return 99;
    }

    ipc_test_begin("M07 SysV/POSIX sem, eventfd, timerfd");
    int semid = -1;
    int efd = -1;
    int plain = -1;
    int tfd = -1;
    char semname[IPC_LAB_NAME_MAX + 4] = { 0 };
    char base[IPC_LAB_NAME_MAX];

    /* 1. SysV SEM_UNDO on abnormal-ish exit. */
    semid = ipc_sem_sysv_create(1);
    if (semid < 0) {
        IPC_SKIP("semget 不可用: %s", ipc_last_error_string());
    }
    /* Start at 1 so child's -1 + SEM_UNDO succeeds without blocking. */
    union ipc_lab_semun arg;
    arg.val = 1;
    IPC_ASSERT(semctl(semid, 0, SETVAL, arg) == 0);
    IPC_ASSERT(ipc_sem_sysv_getval(semid, 0) == 1);
    char idstr[32];
    snprintf(idstr, sizeof(idstr), "%d", semid);
    const char *args[] = { idstr, NULL };
    pid_t pid = ipc_harness_spawn("undo", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    IPC_ASSERT(ipc_sem_sysv_getval(semid, 0) == 1);
    ipc_test_note("SEM_UNDO 在子进程退出后恢复 semval=1");

    /* 2. SysV semtimedop bounded wait + wake. */
    pid = ipc_harness_spawn("wake", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    struct sembuf waitop = { .sem_num = 0, .sem_op = -1, .sem_flg = 0 };
    struct timespec rel = { .tv_sec = 3, .tv_nsec = 0 };
    IPC_ASSERT(ipc_sem_sysv_timedop(semid, &waitop, 1, &rel) == 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    /* 3. POSIX named semaphore. */
    ipc_lab_unique_name(base, sizeof(base), "sem");
    snprintf(semname, sizeof(semname), "/%s", base);
    if (ipc_sem_posix_named_create(semname, 0) != 0) {
        IPC_SKIP("sem_open 不可用: %s", ipc_last_error_string());
    }
    sem_t *named = sem_open(semname, O_RDWR);
    IPC_ASSERT(named != SEM_FAILED);
    const char *args_sem[] = { semname, NULL };
    pid = ipc_harness_spawn("post", args_sem, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    struct timespec abs = abs_timeout_ms(3000);
    IPC_ASSERT(ipc_sem_posix_timedwait(named, &abs) == 0);
    IPC_ASSERT(ipc_sem_posix_timedwait(named, &abs) == 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    sem_close(named);
    IPC_ASSERT(sem_unlink(semname) == 0);
    semname[0] = '\0';

    /* 4. eventfd semaphore semantics + plain accumulation. */
    efd = ipc_eventfd_create(0, EFD_NONBLOCK | EFD_SEMAPHORE);
    IPC_ASSERT(efd >= 0);
    IPC_ASSERT(ipc_eventfd_write(efd, 3) == 8);
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", efd);
    const char *args_efd[] = { fdstr, NULL };
    pid = ipc_harness_spawn("efd", args_efd, efd, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    close(efd);
    efd = -1;

    plain = ipc_eventfd_create(0, EFD_NONBLOCK);
    IPC_ASSERT(plain >= 0);
    uint64_t val = 0;
    IPC_ASSERT(ipc_eventfd_write(plain, 2) == 8);
    IPC_ASSERT(ipc_eventfd_write(plain, 3) == 8);
    IPC_ASSERT(ipc_eventfd_read(plain, &val) == 8 && val == 5);
    IPC_ASSERT(ipc_eventfd_read(plain, &val) == -1 && errno == EAGAIN);
    close(plain);
    plain = -1;

    /* 5. timerfd expiration. */
    tfd = ipc_timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);
    IPC_ASSERT(tfd >= 0);
    IPC_ASSERT(ipc_timerfd_set_relative_ns(tfd, 30000000LL) == 0);
    struct pollfd pfd = { .fd = tfd, .events = POLLIN };
    IPC_ASSERT(poll(&pfd, 1, 2000) == 1 && (pfd.revents & POLLIN));
    IPC_ASSERT(ipc_eventfd_read(tfd, &val) == 8 && val >= 1);
    IPC_ASSERT(ipc_timerfd_set_relative_ns(tfd, 0) == 0);
    pfd.revents = 0;
    IPC_ASSERT(poll(&pfd, 1, 50) == 0);

    close(tfd);
    IPC_ASSERT(ipc_sem_sysv_remove(semid) == 0);
    return ipc_test_end();

cleanup:
    if (semname[0] != '\0') (void)sem_unlink(semname);
    if (semid >= 0) (void)ipc_sem_sysv_remove(semid);
    if (efd >= 0) close(efd);
    if (plain >= 0) close(plain);
    if (tfd >= 0) close(tfd);
    return ipc_test_end();
}
