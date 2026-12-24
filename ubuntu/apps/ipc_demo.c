/* Unified role-based IPC demo: ipc_demo --mechanism <m01..m16> --role <parent|child> */
#include "ipc_lab/common.h"
#include "ipc_lab/dbus_wire.h"
#include "ipc_lab/epoll_events.h"
#include "ipc_lab/error.h"
#include "ipc_lab/fd_passing.h"
#include "ipc_lab/file_ipc.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/inet_sockets.h"
#include "ipc_lab/io_uring_ipc.h"
#include "ipc_lab/pidfd.h"
#include "ipc_lab/pipes.h"
#include "ipc_lab/posix_mq.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/semaphores.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/signals.h"
#include "ipc_lab/sync_primitives.h"
#include "ipc_lab/sysv_msg.h"
#include "ipc_lab/unix_sockets.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/msg.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/uio.h>
#include <unistd.h>

#define DEMO_OK 0
#define DEMO_SKIP 77
#define DEMO_FAIL 1

static int demo_child(int m, int inherited_fd)
{
    switch (m) {
    case 1: {
        ipc_sync_area *a = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                                MAP_SHARED, inherited_fd, 0);
        if (a == MAP_FAILED) return DEMO_FAIL;
        pthread_mutex_lock(&a->mutex);
        a->counter += 1;
        pthread_mutex_unlock(&a->mutex);
        atomic_fetch_add(&a->futex_word, 1);
        ipc_sync_futex_wake(&a->futex_word, 1);
        munmap(a, 4096);
        return DEMO_OK;
    }
    case 2: {
        int got[2] = { -1, -1 };
        int count = 0, flags = 0;
        char buf[16] = { 0 };
        ssize_t n = ipc_fd_recv(inherited_fd, got, 2, &count, buf, sizeof(buf), &flags);
        if (n != 1 || count != 1 || buf[0] != 'D') return DEMO_FAIL;
        char c = 0;
        if (read(got[0], &c, 1) != 1 || c != 'Z') return DEMO_FAIL;
        close(got[0]);
        return DEMO_OK;
    }
    default:
        return DEMO_OK;
    }
}

static int demo_m01(void)
{
    int fd = -1;
    void *map = NULL;
    int rc = DEMO_FAIL;
    if (ipc_probe_memfd(&fd) != 0 || ftruncate(fd, 4096) != 0) {
        rc = DEMO_SKIP;
        goto done;
    }
    map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED || ipc_sync_area_init((ipc_sync_area *)map) != 0) goto done;
    ipc_sync_area *a = (ipc_sync_area *)map;
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", fd);
    const char *args[] = { fdstr, NULL };
    pid_t pid = ipc_harness_spawn("1", args, fd, IPC_LAB_TIMEOUT_MS);
    if (pid <= 0) goto done;
    ipc_sync_futex_wait(&a->futex_word, 0, 3000);
    if (ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) != 0) goto done;
    printf("M01 counter=%d futex_word=%d\n", a->counter,
           atomic_load(&a->futex_word));
    rc = (a->counter == 1 && atomic_load(&a->futex_word) == 1) ? DEMO_OK : DEMO_FAIL;
    ipc_sync_area_destroy(a);
done:
    if (map != NULL && map != MAP_FAILED) munmap(map, 4096);
    if (fd >= 0) close(fd);
    return rc;
}

static int demo_m02(void)
{
    int sv[2] = { -1, -1 }, memfd = -1;
    int rc = DEMO_FAIL;
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0 ||
        ipc_probe_memfd(&memfd) != 0 || write(memfd, "Z", 1) != 1 ||
        lseek(memfd, 0, SEEK_SET) != 0) goto done;
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", sv[1]);
    const char *args[] = { fdstr, NULL };
    pid_t pid = ipc_harness_spawn("2", args, sv[1], IPC_LAB_TIMEOUT_MS);
    if (pid <= 0) goto done;
    close(sv[1]); sv[1] = -1;
    if (ipc_fd_send(sv[0], memfd, "D", 1) != 1) goto done;
    rc = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0 ? DEMO_OK : DEMO_FAIL;
    printf("M02 SCM_RIGHTS 传递 memfd %s\n", rc == DEMO_OK ? "OK" : "FAIL");
done:
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    if (memfd >= 0) close(memfd);
    return rc;
}

static int demo_m03(void)
{
    int fd = -1;
    if (ipc_shm_memfd_create("ipc_demo", &fd) != 0) {
        printf("M03 memfd_create errno=%s\n", ipc_last_error_string());
        return DEMO_SKIP;
    }
    if (ftruncate(fd, 4096) != 0) { close(fd); return DEMO_FAIL; }
    void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { close(fd); return DEMO_FAIL; }
    memset(p, 0x5A, 4096);
    munmap(p, 4096);
    if (ipc_shm_memfd_seal(fd, F_SEAL_WRITE | F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) != 0) {
        close(fd); return DEMO_FAIL;
    }
    printf("M03 memfd 4096B + F_SEAL_* OK\n");
    close(fd);
    return DEMO_OK;
}

static int demo_m04(void)
{
    int p[2];
    if (ipc_pipe_open(p, O_CLOEXEC) != 0) return DEMO_FAIL;
    const char *s = "pipe-demo";
    if (ipc_lab_write_exact(p[1], s, strlen(s)) != (ssize_t)strlen(s)) {
        close(p[0]); close(p[1]); return DEMO_FAIL;
    }
    char buf[32] = { 0 };
    ssize_t n = read(p[0], buf, sizeof(buf) - 1);
    close(p[0]); close(p[1]);
    printf("M04 pipe echo='%s' (%zdB)\n", buf, n);
    return n == (ssize_t)strlen(s) && strcmp(buf, s) == 0 ? DEMO_OK : DEMO_FAIL;
}

static int demo_m05(void)
{
    int id = ipc_sysv_msg_create(IPC_PRIVATE);
    if (id < 0) { printf("M05 msgget errno=%s\n", ipc_last_error_string()); return DEMO_SKIP; }
    int rc = DEMO_FAIL;
    if (ipc_sysv_msg_send(id, 7, "sysv", 4, 0) != 0) goto done;
    char buf[32] = { 0 };
    long mtype = 0;
    if (ipc_sysv_msg_recv(id, 7, buf, sizeof(buf), IPC_NOWAIT, &mtype) == 4 &&
        mtype == 7 && memcmp(buf, "sysv", 4) == 0) {
        printf("M05 SysV msg type=7 OK\n");
        rc = DEMO_OK;
    }
done:
    (void)ipc_sysv_msg_remove(id);
    return rc;
}

static int demo_m06(void)
{
    char base[IPC_LAB_NAME_MAX], name[IPC_LAB_NAME_MAX + 4];
    ipc_lab_unique_name(base, sizeof(base), "demo");
    snprintf(name, sizeof(name), "/%s", base);
    mqd_t mq = mq_open(name, O_CREAT | O_EXCL | O_RDWR | O_NONBLOCK, 0600, NULL);
    if (mq == (mqd_t)-1) {
        printf("M06 mq_open errno=%s\n", ipc_last_error_string());
        return DEMO_SKIP;
    }
    int rc = DEMO_FAIL;
    char buf[8192];
    unsigned prio = 0;
    if (ipc_posix_mq_send(mq, "posix", 5, 20) == 0 &&
        mq_receive(mq, buf, sizeof(buf), &prio) == 5 &&
        prio == 20 && memcmp(buf, "posix", 5) == 0) {
        printf("M06 POSIX MQ prio=%u OK\n", prio);
        rc = DEMO_OK;
    }
    mq_close(mq);
    (void)ipc_posix_mq_unlink(name);
    return rc;
}

static int demo_m07(void)
{
    int efd = ipc_eventfd_create(0, EFD_NONBLOCK | EFD_SEMAPHORE);
    if (efd < 0) return DEMO_SKIP;
    uint64_t v = 0;
    int rc = (ipc_eventfd_write(efd, 2) == 8 &&
              ipc_eventfd_read(efd, &v) == 8 && v == 1) ? DEMO_OK : DEMO_FAIL;
    printf("M07 eventfd EFD_SEMAPHORE read=%llu\n", (unsigned long long)v);
    close(efd);
    return rc;
}

static int demo_m08(void)
{
    sigset_t mask, oldset;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (ipc_sig_block(&mask, &oldset) != 0) return DEMO_FAIL;
    int sfd = ipc_signalfd_create(&mask, SFD_NONBLOCK);
    if (sfd < 0) { (void)pthread_sigmask(SIG_SETMASK, &oldset, NULL); return DEMO_SKIP; }
    pthread_kill(pthread_self(), SIGUSR1);
    struct pollfd pfd = { .fd = sfd, .events = POLLIN };
    struct signalfd_siginfo si;
    int rc = (poll(&pfd, 1, 1000) == 1 &&
              read(sfd, &si, sizeof(si)) == (ssize_t)sizeof(si) &&
              (int)si.ssi_signo == SIGUSR1) ? DEMO_OK : DEMO_FAIL;
    printf("M08 signalfd signo=%u\n", si.ssi_signo);
    close(sfd);
    (void)pthread_sigmask(SIG_SETMASK, &oldset, NULL);
    return rc;
}

static int demo_m09(void)
{
    int sv[2];
    if (ipc_unix_socketpair(SOCK_SEQPACKET, sv) != 0) return DEMO_FAIL;
    int rc = DEMO_FAIL;
    if (send(sv[0], "seq", 3, 0) == 3) {
        char buf[16] = { 0 };
        if (recv(sv[1], buf, sizeof(buf), 0) == 3 && memcmp(buf, "seq", 3) == 0) {
            printf("M09 AF_UNIX SEQPACKET OK\n");
            rc = DEMO_OK;
        }
    }
    close(sv[0]); close(sv[1]);
    return rc;
}

static int demo_m10(void)
{
    uint16_t port = 0;
    int lfd = ipc_inet_listen(AF_INET, &port);
    if (lfd < 0) return DEMO_SKIP;
    int cfd = ipc_inet_connect(AF_INET, port);
    if (cfd < 0) { close(lfd); return DEMO_FAIL; }
    int sfd = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);
    if (sfd < 0) { close(cfd); close(lfd); return DEMO_FAIL; }
    int rc = DEMO_FAIL;
    if (ipc_inet_send_frame(cfd, "tcp", 3) == 0) {
        /* length-prefixed frame from send_frame is 7 bytes */
        char buf[16] = { 0 };
        ssize_t n = ipc_lab_read_exact(sfd, buf, 7);
        if (n == 7 && memcmp(buf + 4, "tcp", 3) == 0) {
            printf("M10 127.0.0.1:%u TCP frame OK\n", (unsigned)port);
            rc = DEMO_OK;
        }
    }
    close(sfd); close(cfd); close(lfd);
    return rc;
}

static int demo_m11(void)
{
    int ep = ipc_epoll_create(0), p[2];
    if (ep < 0 || pipe2(p, O_CLOEXEC | O_NONBLOCK) != 0) return DEMO_FAIL;
    int rc = DEMO_FAIL;
    if (ipc_epoll_add(ep, p[0], EPOLLIN, 1) == 0 && write(p[1], "E", 1) == 1) {
        struct epoll_event out;
        if (ipc_epoll_wait(ep, &out, 1, 1000) == 1 && out.data.u64 == 1) {
            printf("M11 epoll ready u64=%llu\n", (unsigned long long)out.data.u64);
            rc = DEMO_OK;
        }
    }
    close(p[0]); close(p[1]); close(ep);
    return rc;
}

static int demo_m12(void)
{
    int fd = ipc_pidfd_open(getpid(), 0);
    if (fd < 0) { printf("M12 pidfd_open errno=%s\n", ipc_last_error_string()); return DEMO_SKIP; }
    int rc = ipc_pidfd_send_signal(fd, 0, NULL, 0) == 0 ? DEMO_OK : DEMO_FAIL;
    int stolen = ipc_pidfd_getfd(fd, 0, 0);
    printf("M12 pidfd self signal0 OK; pidfd_getfd=%d errno=%s\n",
           stolen, ipc_last_error_string());
    if (stolen >= 0) close(stolen);
    close(fd);
    return rc;
}

static int demo_m13(void)
{
    ipc_uring_ring ring;
    memset(&ring, 0, sizeof(ring));
    ring.fd = -1;
    if (ipc_uring_setup_ring(&ring, 8) != 0) {
        printf("M13 io_uring_setup errno=%s\n", ipc_last_error_string());
        return DEMO_SKIP;
    }
    int rc = DEMO_FAIL;
    if (ipc_uring_submit_nop(&ring, 42) == 1) {
        struct io_uring_cqe *cqe = NULL;
        if (ipc_uring_wait_cqe(&ring, &cqe, 2000) == 0 &&
            cqe->res == 0 && cqe->user_data == 42) {
            printf("M13 io_uring NOP res=%d features=0x%x\n",
                   cqe->res, ring.params.features);
            ipc_uring_advance_cq(&ring);
            rc = DEMO_OK;
        }
    }
    ipc_uring_close_ring(&ring);
    return rc;
}

static int demo_m14(void)
{
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) return DEMO_FAIL;
    char guid[64] = { 0 };
    int rc = DEMO_FAIL;
    pid_t pid = fork();
    if (pid == 0) {
        close(sv[0]);
        int sr = ipc_dbus_sasl_server(sv[1], "0123456789abcdef0123456789abcdef");
        close(sv[1]);
        _exit(sr == 0 ? 0 : 1);
    }
    close(sv[1]);
    if (pid > 0 && ipc_dbus_sasl_client(sv[0], guid, sizeof(guid)) == 0 &&
        ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0) {
        ipc_dbus_msg m;
        memset(&m, 0, sizeof(m));
        m.type = IPC_DBUS_TYPE_METHOD_CALL;
        m.serial = 1;
        snprintf(m.path, sizeof(m.path), "/org/ipc/demo");
        snprintf(m.member, sizeof(m.member), "Hello");
        snprintf(m.body, sizeof(m.body), "world");
        m.body_len = strlen(m.body);
        unsigned char wire[512];
        ssize_t n = ipc_dbus_message_encode(&m, wire, sizeof(wire));
        ipc_dbus_msg dec;
        if (n > 0 && ipc_dbus_message_decode(wire, (size_t)n, &dec) == 0 &&
            strcmp(dec.body, "world") == 0) {
            printf("M14 D-Bus SASL EXTERNAL + wire %zdB OK\n", n);
            rc = DEMO_OK;
        }
    }
    close(sv[0]);
    if (pid > 0) (void)ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    if (ipc_dbus_binder_probe() != 0) {
        printf("M14 /dev/binder: %s\n", ipc_last_error_string());
    }
    return rc;
}

static int demo_m15(void)
{
    char dir[64];
    if (ipc_lab_temp_dir(dir, sizeof(dir)) == NULL) return DEMO_FAIL;
    int ino = ipc_inotify_init_fd();
    int rc = DEMO_FAIL;
    if (ino >= 0 && ipc_inotify_watch(ino, dir, IN_MOVED_TO) >= 0 &&
        ipc_file_publish(dir, "demo.txt", "file", 4, NULL) == 0) {
        unsigned char raw[4096];
        ssize_t n = ipc_inotify_next_event(ino, raw, sizeof(raw), 1000);
        if (n > 0) {
            printf("M15 inotify event bytes=%zd, file published\n", n);
            rc = DEMO_OK;
        }
    }
    if (ino >= 0) close(ino);
    ipc_lab_cleanup_temp_dir(dir);
    return rc;
}

static int demo_m16(void)
{
    ipc_probe_env_summary();
    int e = 0;
    if (ipc_probe_unshare_ipc_ns() != 0) e = errno;
    printf("M16 unshare(CLONE_NEWIPC) errno=%s\n", ipc_format_errno(e));
    return DEMO_OK;
}

static int demo_parent(int m)
{
    switch (m) {
    case 1: return demo_m01();
    case 2: return demo_m02();
    case 3: return demo_m03();
    case 4: return demo_m04();
    case 5: return demo_m05();
    case 6: return demo_m06();
    case 7: return demo_m07();
    case 8: return demo_m08();
    case 9: return demo_m09();
    case 10: return demo_m10();
    case 11: return demo_m11();
    case 12: return demo_m12();
    case 13: return demo_m13();
    case 14: return demo_m14();
    case 15: return demo_m15();
    case 16: return demo_m16();
    default: return DEMO_FAIL;
    }
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        int m = 0, fd = -1;
        if (ipc_lab_parse_int(argv[2], &m) != 0) return 99;
        if (argc >= 4) {
            ipc_lab_parse_int(argv[3], &fd);
        }
        return demo_child(m, fd);
    }
    const char *mech = "m01", *role = "parent";
    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "--mechanism") == 0) mech = argv[i + 1];
        else if (strcmp(argv[i], "--role") == 0) role = argv[i + 1];
    }
    int m = 0;
    if (strlen(mech) >= 3 && (mech[0] == 'm' || mech[0] == 'M')) {
        m = atoi(mech + 1);
    } else {
        fprintf(stderr, "usage: ipc_demo --mechanism <m01..m16> --role <parent|child>\n");
        return 2;
    }
    if (m < 1 || m > 16) {
        fprintf(stderr, "unknown mechanism: %s\n", mech);
        return 2;
    }
    if (strcmp(role, "child") == 0) {
        return demo_child(m, -1);
    }
    if (strcmp(role, "parent") != 0) {
        fprintf(stderr, "unknown role: %s\n", role);
        return 2;
    }
    return demo_parent(m);
}
