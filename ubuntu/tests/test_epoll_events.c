#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/epoll_events.h"
#include "ipc_lab/posix_mq.h"
#include "ipc_lab/semaphores.h"
#include "ipc_lab/signals.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <unistd.h>

#define EV_PIPE 1
#define EV_EFD 2
#define EV_UNIX 3
#define EV_SIG 4
#define EV_TIMER 5
#define EV_MQ 6

int main(void)
{
    ipc_test_begin("M11 epoll 六类 fd 统一事件面 + ET/ONESHOT");
    int ep = -1;
    int ep2 = -1;
    int p[2] = { -1, -1 };
    int efd = -1;
    int sv[2] = { -1, -1 };
    int sfd = -1;
    int tfd = -1;
    mqd_t mq = (mqd_t)-1;
    int et[2] = { -1, -1 };
    int one[2] = { -1, -1 };
    char mqname[IPC_LAB_NAME_MAX + 4] = { 0 };
    char base[IPC_LAB_NAME_MAX];
    sigset_t mask, oldset;
    int rc = 0;
    memset(&mask, 0, sizeof(mask));
    memset(&oldset, 0, sizeof(oldset));

    ep = ipc_epoll_create(0);
    IPC_ASSERT(ep >= 0);
    if (ep < 0) goto cleanup;

    /* 1. pipe */
    IPC_ASSERT(pipe2(p, O_CLOEXEC | O_NONBLOCK) == 0);
    IPC_ASSERT(write(p[1], "P", 1) == 1);
    IPC_ASSERT(ipc_epoll_add(ep, p[0], EPOLLIN, EV_PIPE) == 0);
    /* 2. eventfd */
    efd = ipc_eventfd_create(0, EFD_NONBLOCK);
    IPC_ASSERT(efd >= 0);
    uint64_t unit = 1;
    IPC_ASSERT(ipc_eventfd_write(efd, unit) == 8);
    IPC_ASSERT(ipc_epoll_add(ep, efd, EPOLLIN, EV_EFD) == 0);
    /* 3. AF_UNIX socketpair */
    IPC_ASSERT(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, sv) == 0);
    IPC_ASSERT(send(sv[0], "U", 1, MSG_NOSIGNAL) == 1);
    IPC_ASSERT(ipc_epoll_add(ep, sv[1], EPOLLIN, EV_UNIX) == 0);
    /* 4. signalfd (block mask BEFORE creating signalfd) */
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    IPC_ASSERT(ipc_sig_block(&mask, &oldset) == 0);
    sfd = ipc_signalfd_create(&mask, SFD_NONBLOCK);
    IPC_ASSERT(sfd >= 0);
    IPC_ASSERT(pthread_kill(pthread_self(), SIGUSR1) == 0);
    IPC_ASSERT(ipc_epoll_add(ep, sfd, EPOLLIN, EV_SIG) == 0);
    /* 5. timerfd */
    tfd = ipc_timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);
    IPC_ASSERT(tfd >= 0);
    IPC_ASSERT(ipc_timerfd_set_relative_ns(tfd, 20000000LL) == 0);
    IPC_ASSERT(ipc_epoll_add(ep, tfd, EPOLLIN, EV_TIMER) == 0);
    /* 6. POSIX mqd */
    ipc_lab_unique_name(base, sizeof(base), "ep");
    snprintf(mqname, sizeof(mqname), "/%s", base);
    mq = mq_open(mqname, O_CREAT | O_EXCL | O_RDWR | O_NONBLOCK, 0600, NULL);
    IPC_ASSERT(mq != (mqd_t)-1);
    IPC_ASSERT(ipc_posix_mq_send(mq, "M", 1, 1) == 0);
    IPC_ASSERT(ipc_epoll_add(ep, (int)mq, EPOLLIN, EV_MQ) == 0);

    unsigned seen = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 3000;
    while (seen != 0x3F && ipc_lab_now_ms() < deadline) {
        struct epoll_event out[8];
        int n = ipc_epoll_wait(ep, out, 8, 200);
        for (int i = 0; i < n; ++i) {
            uint64_t id = out[i].data.u64;
            if ((seen & (1u << (id - 1))) != 0) {
                continue;
            }
            if (id == EV_PIPE) {
                char c;
                IPC_ASSERT(read(p[0], &c, 1) == 1 && c == 'P');
                IPC_ASSERT(read(p[0], &c, 1) == -1 && errno == EAGAIN);
            } else if (id == EV_EFD) {
                uint64_t v;
                IPC_ASSERT(ipc_eventfd_read(efd, &v) == 8 && v == 1);
                IPC_ASSERT(ipc_eventfd_read(efd, &v) == -1 && errno == EAGAIN);
            } else if (id == EV_UNIX) {
                char c;
                IPC_ASSERT(recv(sv[1], &c, 1, 0) == 1 && c == 'U');
                IPC_ASSERT(recv(sv[1], &c, 1, 0) == -1 && errno == EAGAIN);
            } else if (id == EV_SIG) {
                struct signalfd_siginfo si;
                IPC_ASSERT(read(sfd, &si, sizeof(si)) == (ssize_t)sizeof(si) &&
                           (int)si.ssi_signo == SIGUSR1);
                IPC_ASSERT(read(sfd, &si, sizeof(si)) == -1 && errno == EAGAIN);
            } else if (id == EV_TIMER) {
                uint64_t v;
                IPC_ASSERT(ipc_eventfd_read(tfd, &v) == 8 && v >= 1);
                IPC_ASSERT(ipc_eventfd_read(tfd, &v) == -1 && errno == EAGAIN);
            } else if (id == EV_MQ) {
                char c[8192];
                unsigned prio;
                IPC_ASSERT(mq_receive(mq, c, sizeof(c), &prio) == 1 && c[0] == 'M' && prio == 1);
                IPC_ASSERT(mq_receive(mq, c, sizeof(c), &prio) == -1 && errno == EAGAIN);
            }
            seen |= (1u << (id - 1));
        }
    }
    IPC_ASSERT_MSG(seen == 0x3F, "epoll 汇合掩码=0x%x (期望 0x3f)", seen);

    ep2 = epoll_create1(EPOLL_CLOEXEC);
    IPC_ASSERT(ep2 >= 0);
    /* ET: partial drain with remaining data does not re-notify. */
    IPC_ASSERT(pipe2(et, O_CLOEXEC | O_NONBLOCK) == 0);
    IPC_ASSERT(ipc_epoll_add(ep2, et[0], EPOLLIN | EPOLLET, 99) == 0);
    IPC_ASSERT(write(et[1], "xy", 2) == 2);
    struct epoll_event out;
    IPC_ASSERT(ipc_epoll_wait(ep2, &out, 1, 500) == 1 && out.data.u64 == 99);
    char c = 0;
    IPC_ASSERT(read(et[0], &c, 1) == 1 && c == 'x');
    IPC_ASSERT(ipc_epoll_wait(ep2, &out, 1, 50) == 0);
    IPC_ASSERT(read(et[0], &c, 1) == 1 && c == 'y');

    /* EPOLLONESHOT: must rearm with EPOLL_CTL_MOD. */
    IPC_ASSERT(pipe2(one, O_CLOEXEC | O_NONBLOCK) == 0);
    IPC_ASSERT(ipc_epoll_add(ep2, one[0], EPOLLIN | EPOLLONESHOT, 100) == 0);
    IPC_ASSERT(write(one[1], "z", 1) == 1);
    IPC_ASSERT(ipc_epoll_wait(ep2, &out, 1, 500) == 1 && out.data.u64 == 100);
    IPC_ASSERT(ipc_epoll_wait(ep2, &out, 1, 50) == 0);
    IPC_ASSERT(ipc_epoll_mod(ep2, one[0], EPOLLIN | EPOLLONESHOT, 100) == 0);
    IPC_ASSERT(ipc_epoll_wait(ep2, &out, 1, 500) == 1 && out.data.u64 == 100);
    IPC_ASSERT(read(one[0], &c, 1) == 1 && c == 'z');

    rc = ipc_test_end();
cleanup:
    if (p[0] >= 0) close(p[0]);
    if (p[1] >= 0) close(p[1]);
    if (efd >= 0) close(efd);
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    if (sfd >= 0) close(sfd);
    if (tfd >= 0) close(tfd);
    if (et[0] >= 0) close(et[0]);
    if (et[1] >= 0) close(et[1]);
    if (one[0] >= 0) close(one[0]);
    if (one[1] >= 0) close(one[1]);
    if (mq != (mqd_t)-1) mq_close(mq);
    if (mqname[0] != '\0') (void)mq_unlink(mqname);
    if (ep >= 0) close(ep);
    if (ep2 >= 0) close(ep2);
    (void)pthread_sigmask(SIG_SETMASK, &oldset, NULL);
    return rc;
}
