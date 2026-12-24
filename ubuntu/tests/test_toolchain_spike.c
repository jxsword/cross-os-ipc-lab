#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <linux/io_uring.h>

static int child_harness(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return 0;
}

static int child_fd_pass(int argc, char **argv)
{
    if (argc < 2) {
        return 2;
    }
    int sock;
    if (ipc_lab_parse_int(argv[1], &sock) != 0 || sock < 0) {
        return 3;
    }
    char buf[64] = { 0 };
    char cmsgbuf[CMSG_SPACE(sizeof(int))];
    struct iovec iov = { .iov_base = buf, .iov_len = sizeof(buf) };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cmsgbuf;
    msg.msg_controllen = sizeof(cmsgbuf);
    ssize_t n = recvmsg(sock, &msg, 0);
    if (n != 1 || buf[0] != 'Z') {
        return 4;
    }
    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    if (cmsg == NULL || cmsg->cmsg_level != SOL_SOCKET ||
        cmsg->cmsg_type != SCM_RIGHTS || cmsg->cmsg_len != CMSG_LEN(sizeof(int))) {
        return 5;
    }
    int got = -1;
    memcpy(&got, CMSG_DATA(cmsg), sizeof(got));
    if (got == sock) {
        return 6;
    }
    char rd = 0;
    if (read(got, &rd, 1) != 1 || rd != 'Q') {
        return 7;
    }
    close(got);
    return 0;
}

static void probe_harness_and_fd(void)
{
    ipc_test_begin("fork/exec harness + SCM_RIGHTS minimal");
    int sv[2] = { -1, -1 };
    IPC_ASSERT(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0);
    int memfd = -1;
    if (ipc_probe_memfd(&memfd) != 0) {
        IPC_SKIP("memfd_create 不可用: %s", ipc_last_error_string());
    }
    IPC_ASSERT(write(memfd, "Q", 1) == 1);
    IPC_ASSERT(lseek(memfd, 0, SEEK_SET) == 0);

    const char *args[] = { NULL, NULL };
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", sv[1]);
    args[0] = fdstr;
    pid_t pid = ipc_harness_spawn("fd", args, sv[1], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(sv[1]);
    sv[1] = -1;

    char payload = 'Z';
    char cmsgbuf[CMSG_SPACE(sizeof(int))];
    struct iovec iov = { .iov_base = &payload, .iov_len = 1 };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cmsgbuf;
    msg.msg_controllen = sizeof(cmsgbuf);
    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cmsg), &memfd, sizeof(memfd));
    msg.msg_controllen = cmsg->cmsg_len;
    IPC_ASSERT(sendmsg(sv[0], &msg, 0) == 1);

    int status = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(status == 0, "child status=%d", status);
    close(sv[0]);
    close(memfd);
    return;
cleanup:
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    if (memfd >= 0) close(memfd);
}

static void probe_seqpacket_and_passcred(void)
{
    ipc_test_begin("SOCK_SEQPACKET + SO_PASSCRED");
    int sv[2] = { -1, -1 };
    IPC_ASSERT(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) == 0);
    int on = 1;
    IPC_ASSERT(setsockopt(sv[1], SOL_SOCKET, SO_PASSCRED, &on, sizeof(on)) == 0);
    char out[8] = "abcdef";
    IPC_ASSERT(send(sv[0], out, 6, 0) == 6);
    char in[16] = { 0 };
    char cbuf[CMSG_SPACE(sizeof(struct ucred))];
    struct iovec iov = { .iov_base = in, .iov_len = sizeof(in) };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = sizeof(cbuf);
    ssize_t n = recvmsg(sv[1], &msg, 0);
    IPC_ASSERT(n == 6 && memcmp(in, "abcdef", 6) == 0);
    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    IPC_ASSERT(cmsg != NULL && cmsg->cmsg_type == SCM_CREDENTIALS);
    struct ucred uc;
    memcpy(&uc, CMSG_DATA(cmsg), sizeof(uc));
    IPC_ASSERT(uc.pid == getpid());
    close(sv[0]);
    close(sv[1]);
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "fd") == 0) {
            return child_fd_pass(argc - 2, argv + 2);
        }
        if (strcmp(argv[2], "harness") == 0) {
            return child_harness(argc - 2, argv + 2);
        }
        return 99;
    }

    ipc_test_begin("Phase 1 toolchain spike");
    IPC_ASSERT(ipc_probe_headers() == 0);

    int fd = -1;
    if (ipc_probe_memfd(&fd) != 0) {
        ipc_test_note("memfd_create errno=%s", ipc_last_error_string());
        IPC_SKIP("memfd_create 不可用: %s", ipc_last_error_string());
    }
    IPC_ASSERT(fcntl(fd, F_ADD_SEALS, F_SEAL_SEAL) == 0);
    close(fd);
    fd = -1;

    if (ipc_probe_pidfd(&fd) != 0) {
        ipc_test_note("pidfd_open errno=%s", ipc_last_error_string());
    } else {
        close(fd);
        fd = -1;
    }

    if (ipc_probe_io_uring() != 0) {
        ipc_test_note("io_uring_setup errno=%s", ipc_last_error_string());
    }

    if (ipc_probe_unshare_ipc_ns() != 0) {
        ipc_test_note("unshare(CLONE_NEWIPC) errno=%s", ipc_last_error_string());
    }

    char mqname[IPC_LAB_NAME_MAX];
    ipc_lab_unique_name(mqname, sizeof(mqname), "spike");
    char mqfull[IPC_LAB_NAME_MAX + 4];
    snprintf(mqfull, sizeof(mqfull), "/%s", mqname);
    if (ipc_probe_posix_mq(mqfull) != 0) {
        ipc_test_note("mq_open errno=%s", ipc_last_error_string());
    }

    struct stat st;
    ipc_test_note("/dev/mqueue stat=%d, /dev/shm stat=%d",
                  stat("/dev/mqueue", &st) == 0 ? 0 : -1,
                  stat("/dev/shm", &st) == 0 ? 0 : -1);
    ipc_probe_env_summary();

    const char *args[] = { NULL };
    pid_t pid = ipc_harness_spawn("harness", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    probe_seqpacket_and_passcred();
    probe_harness_and_fd();
    return ipc_test_end();

cleanup:
    if (fd >= 0) close(fd);
    return ipc_test_end();
}
