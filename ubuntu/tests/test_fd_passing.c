#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/fd_passing.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/test.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int count_open_fds(void)
{
    DIR *d = opendir("/proc/self/fd");
    if (d == NULL) {
        return -1;
    }
    int n = 0;
    while (readdir(d) != NULL) {
        n++;
    }
    closedir(d);
    return n;
}

static int child_partner(int sock, pid_t parent_pid)
{
    int on = 1;
    (void)setsockopt(sock, SOL_SOCKET, SO_PASSCRED, &on, sizeof(on));
    /* Step 1: SCM_RIGHTS + shared file offset. */
    int fds[2] = { -1, -1 };
    int count = 0;
    int flags = 0;
    char data[16] = { 0 };
    ssize_t n = ipc_fd_recv(sock, fds, 2, &count, data, sizeof(data), &flags);
    if (n != 1 || count != 1 || data[0] != 'A') {
        ipc_log("CHILD", "step1 n=%zd count=%d flags=0x%x data0=0x%02x errno=%s",
                n, count, flags, (unsigned char)data[0], ipc_last_error_string());
        return 10;
    }
    char got[3] = { 0 };
    if (read(fds[0], got, 2) != 2 || memcmp(got, "34", 2) != 0) {
        return 11;
    }
    close(fds[0]);
    if (send(sock, "k", 1, MSG_NOSIGNAL) != 1) {
        return 12;
    }

    /* Step 2: SCM_CREDENTIALS + SO_PEERCRED. */
    struct ucred uc;
    memset(&uc, 0, sizeof(uc));
    if (ipc_creds_recv(sock, &uc) != 0) {
        return 13;
    }
    if (uc.pid != parent_pid) {
        return 14;
    }
    struct ucred peer;
    if (ipc_peer_cred(sock, &peer) != 0 || peer.pid != parent_pid) {
        return 15;
    }
    if (send(sock, "c", 1, MSG_NOSIGNAL) != 1) {
        return 16;
    }

    /* Step 3: MSG_CTRUNC with a 1-fd ancillary buffer while 2 fds are sent. */
    int before = count_open_fds();
    int trunc_fds[1] = { -1 };
    count = 0;
    flags = 0;
    n = ipc_fd_recv_with_cmsg_cap(sock, trunc_fds, 1, &count, data, sizeof(data),
                                  &flags, CMSG_SPACE(sizeof(struct ucred)) + CMSG_LEN(sizeof(int)));
    if (n != 1 || data[0] != 'T' || count != 1 || !(flags & MSG_CTRUNC)) {
        ipc_log("CHILD", "MSG_CTRUNC 检查失败 n=%zd count=%d flags=0x%x", n, count, flags);
        return 17;
    }
    char one = 0;
    /* First (retained) fd is memfd whose shared offset is now 7 -> '7'. */
    if (read(trunc_fds[0], &one, 1) != 1 || one != '7') {
        ipc_log("CHILD", "截断后保留的 fd 读到 0x%02x", (unsigned char)one);
        return 18;
    }
    close(trunc_fds[0]);
    int after = count_open_fds();
    if (after != before) {
        ipc_log("CHILD", "fd 泄漏: before=%d after=%d", before, after);
        return 19;
    }
    if (send(sock, "t", 1, MSG_NOSIGNAL) != 1) {
        return 20;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "partner") == 0) {
        int sock, parent_pid;
        ipc_lab_parse_int(argv[3], &sock);
        ipc_lab_parse_int(argv[4], &parent_pid);
        return child_partner(sock, (pid_t)parent_pid);
    }

    ipc_test_begin("M02 SCM_RIGHTS / SCM_CREDENTIALS / SO_PEERCRED");
    int sv[2] = { -1, -1 };
    int memfd = -1;
    int extra = -1;
    IPC_ASSERT(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0);
    int passcred = 1;
    IPC_ASSERT(setsockopt(sv[0], SOL_SOCKET, SO_PASSCRED, &passcred,
                          sizeof(passcred)) == 0);

    IPC_ASSERT(ipc_probe_memfd(&memfd) == 0);
    IPC_ASSERT(write(memfd, "0123456789", 10) == 10);
    IPC_ASSERT(lseek(memfd, 3, SEEK_SET) == 3);

    char sockstr[16], pidstr[16];
    snprintf(sockstr, sizeof(sockstr), "%d", sv[1]);
    snprintf(pidstr, sizeof(pidstr), "%ld", (long)getpid());
    const char *args[] = { sockstr, pidstr, NULL };
    pid_t pid = ipc_harness_spawn("partner", args, sv[1], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(sv[1]);
    sv[1] = -1;

    IPC_ASSERT(ipc_fd_send(sv[0], memfd, "A", 1) == 1);
    char ack = 0;
    IPC_ASSERT(recv(sv[0], &ack, 1, 0) == 1 && ack == 'k');
    char rest[3] = { 0 };
    IPC_ASSERT(read(memfd, rest, 2) == 2 && memcmp(rest, "56", 2) == 0);
    ipc_test_note("接收端 fd 与发送端共享文件偏移量 (读到 %s)", rest);

    IPC_ASSERT(ipc_creds_send(sv[0], getpid(), getuid(), getgid()) == 1);
    IPC_ASSERT(recv(sv[0], &ack, 1, 0) == 1 && ack == 'c');

    IPC_ASSERT(ipc_probe_memfd(&extra) == 0);
    IPC_ASSERT(write(extra, "P", 1) == 1);
    IPC_ASSERT(lseek(extra, 0, SEEK_SET) == 0);
    IPC_ASSERT(ipc_fd_send_two(sv[0], memfd, extra, "T", 1) == 1);
    IPC_ASSERT(recv(sv[0], &ack, 1, 0) == 1 && ack == 't');

    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "partner child status=%d", st);

    close(memfd);
    close(extra);
    close(sv[0]);
    return ipc_test_end();
}
