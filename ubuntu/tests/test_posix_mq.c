#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/posix_mq.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <time.h>

static int child_sender(const char *name)
{
    mqd_t mq = mq_open(name, O_WRONLY | O_NONBLOCK);
    if (mq == (mqd_t)-1) {
        return 10;
    }
    if (ipc_posix_mq_send(mq, "P31", 3, 31) != 0) return 11;
    if (ipc_posix_mq_send(mq, "P10", 3, 10) != 0) return 12;
    if (ipc_posix_mq_send(mq, "P0a", 3, 0) != 0) return 13;
    if (ipc_posix_mq_send(mq, "P0b", 3, 0) != 0) return 14;
    mq_close(mq);
    return 0;
}

static int child_wake(const char *name)
{
    mqd_t mq = mq_open(name, O_WRONLY | O_NONBLOCK);
    if (mq == (mqd_t)-1) {
        return 20;
    }
    int rc = ipc_posix_mq_send(mq, "WAKE", 4, 5);
    mq_close(mq);
    return rc == 0 ? 0 : 21;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "sender") == 0) return child_sender(argv[3]);
        if (strcmp(argv[2], "wake") == 0) return child_wake(argv[3]);
        return 99;
    }

    ipc_test_begin("M06 POSIX message queue + mq_notify + epoll");
    char base[IPC_LAB_NAME_MAX];
    char name[IPC_LAB_NAME_MAX + 4];
    ipc_lab_unique_name(base, sizeof(base), "mq");
    snprintf(name, sizeof(name), "/%s", base);

    struct mq_attr attr;
    memset(&attr, 0, sizeof(attr));
    attr.mq_maxmsg = 4;
    attr.mq_msgsize = 1024;
    mqd_t mq = mq_open(name, O_CREAT | O_EXCL | O_RDWR | O_NONBLOCK, 0600, &attr);
    if (mq == (mqd_t)-1) {
        IPC_SKIP("mq_open 不可用: %s", ipc_last_error_string());
    }
    struct mq_attr got;
    IPC_ASSERT(mq_getattr(mq, &got) == 0 && got.mq_maxmsg == 4);

    const char *args[] = { name, NULL };
    pid_t pid = ipc_harness_spawn("sender", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    char buf[1024];
    unsigned prio = 0;
    IPC_ASSERT(mq_receive(mq, buf, sizeof(buf), &prio) == 3 && prio == 31 &&
               memcmp(buf, "P31", 3) == 0);
    IPC_ASSERT(mq_receive(mq, buf, sizeof(buf), &prio) == 3 && prio == 10 &&
               memcmp(buf, "P10", 3) == 0);
    IPC_ASSERT(mq_receive(mq, buf, sizeof(buf), &prio) == 3 && prio == 0 &&
               memcmp(buf, "P0a", 3) == 0);
    IPC_ASSERT(mq_receive(mq, buf, sizeof(buf), &prio) == 3 && prio == 0 &&
               memcmp(buf, "P0b", 3) == 0);

    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    now.tv_nsec += 100000000L;
    if (now.tv_nsec >= 1000000000L) { now.tv_sec++; now.tv_nsec -= 1000000000L; }
    /* mq_timedreceive needs a blocking descriptor to exercise ETIMEDOUT. */
    mqd_t blk = mq_open(name, O_RDONLY);
    IPC_ASSERT(blk != (mqd_t)-1);
    IPC_ASSERT_ERRNO(ipc_posix_mq_timedreceive(blk, buf, sizeof(buf), &prio, &now), ETIMEDOUT);
    mq_close(blk);

    /* mq_notify requires a read-only mqd. */
    mqd_t ro = mq_open(name, O_RDONLY | O_NONBLOCK);
    IPC_ASSERT(ro != (mqd_t)-1);

    sigset_t set, oldset;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    IPC_ASSERT(pthread_sigmask(SIG_BLOCK, &set, &oldset) == 0);

    struct sigevent sev;
    memset(&sev, 0, sizeof(sev));
    sev.sigev_notify = SIGEV_SIGNAL;
    sev.sigev_signo = SIGUSR1;
    sev.sigev_value.sival_int = 4242;
    IPC_ASSERT(ipc_posix_mq_notify(ro, &sev) == 0);
    /* One registration at a time. */
    IPC_ASSERT_ERRNO(ipc_posix_mq_notify(ro, &sev), EBUSY);

    pid = ipc_harness_spawn("wake", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    struct timespec wait = { .tv_sec = 3, .tv_nsec = 0 };
    int sig = sigtimedwait(&set, NULL, &wait);
    IPC_ASSERT_MSG(sig == SIGUSR1, "mq_notify signal=%d errno=%s",
                   sig, ipc_last_error_string());
    IPC_ASSERT(mq_receive(mq, buf, sizeof(buf), &prio) == 4 && prio == 5 &&
               memcmp(buf, "WAKE", 4) == 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    /* Receiving disarms the one-shot notification; re-register then disarm explicitly. */
    IPC_ASSERT(ipc_posix_mq_notify(ro, &sev) == 0);
    IPC_ASSERT(ipc_posix_mq_notify(ro, NULL) == 0);

    /* mqd in epoll */
    int ep = epoll_create1(EPOLL_CLOEXEC);
    IPC_ASSERT(ep >= 0);
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.events = EPOLLIN;
    ev.data.fd = (int)mq;
    IPC_ASSERT(epoll_ctl(ep, EPOLL_CTL_ADD, (int)mq, &ev) == 0);
    pid = ipc_harness_spawn("wake", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    struct epoll_event out;
    int ready = epoll_wait(ep, &out, 1, 3000);
    IPC_ASSERT(ready == 1 && (out.events & EPOLLIN));
    IPC_ASSERT(mq_receive(mq, buf, sizeof(buf), &prio) == 4 &&
               memcmp(buf, "WAKE", 4) == 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    IPC_ASSERT(pthread_sigmask(SIG_SETMASK, &oldset, NULL) == 0);
    close(ep);
    mq_close(ro);
    mq_close(mq);
    IPC_ASSERT(ipc_posix_mq_unlink(name) == 0);
    return ipc_test_end();

cleanup:
    (void)ipc_posix_mq_unlink(name);
    return ipc_test_end();
}
