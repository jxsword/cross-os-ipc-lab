#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/fd_passing.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/unix_sockets.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int child_pair(int sock, int type)
{
    char buf[256];
    if (type == SOCK_STREAM) {
        const char *frames[] = { "one", "two!", "three!!" };
        for (int i = 0; i < 3; ++i) {
            size_t len = strlen(frames[i]);
            if (send(sock, frames[i], len, 0) != (ssize_t)len) return 10;
        }
        for (int i = 0; i < 3; ++i) {
            size_t expect = strlen(frames[i]);
            if (ipc_lab_read_exact(sock, buf, expect) != (ssize_t)expect ||
                memcmp(buf, frames[i], expect) != 0) return 11;
        }
    } else {
        /* DGRAM / SEQPACKET: 3 preserved boundaries. */
        const char *frames[] = { "AAAAA", "BBBBBBBBBBB", "C" };
        for (int i = 0; i < 3; ++i) {
            size_t len = strlen(frames[i]);
            if (send(sock, frames[i], len, 0) != (ssize_t)len) return 20;
        }
        for (int i = 0; i < 3; ++i) {
            ssize_t n = recv(sock, buf, sizeof(buf), 0);
            if (n != (ssize_t)strlen(frames[i]) ||
                memcmp(buf, frames[i], (size_t)n) != 0) return 21;
        }
    }
    return 0;
}

static int child_named_client(const char *addr_str, int abstract)
{
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    socklen_t alen;
    if (abstract) {
        size_t n = strlen(addr_str);
        addr.sun_path[0] = '\0';
        memcpy(addr.sun_path + 1, addr_str, n);
        alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + n);
    } else {
        size_t n = strlen(addr_str);
        memcpy(addr.sun_path, addr_str, n + 1);
        alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + n + 1);
    }
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return 30;
    if (connect(fd, (struct sockaddr *)&addr, alen) != 0) return 31;
    if (send(fd, "HELLO", 5, 0) != 5) return 32;
    char buf[16] = { 0 };
    if (recv(fd, buf, 5, 0) != 5 || memcmp(buf, "WORLD", 5) != 0) return 33;
    close(fd);
    return 0;
}

static void test_pair_type(int type, const char *label)
{
    ipc_test_begin(label);
    int sv[2] = { -1, -1 };
    if (ipc_unix_socketpair(type, sv) != 0) {
        IPC_SKIP("%s socketpair 失败: %s", label, ipc_last_error_string());
    }
    char fdstr[16], typestr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", sv[1]);
    snprintf(typestr, sizeof(typestr), "%d", type);
    const char *args[] = { fdstr, typestr, NULL };
    pid_t pid = ipc_harness_spawn("pair", args, sv[1], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(sv[1]);
    sv[1] = -1;

    char buf[256];
    if (type == SOCK_STREAM) {
        const char *frames[] = { "one", "two!", "three!!" };
        for (int i = 0; i < 3; ++i) {
            size_t expect = strlen(frames[i]);
            ssize_t n = ipc_lab_read_exact(sv[0], buf, expect);
            IPC_ASSERT(n == (ssize_t)expect &&
                       memcmp(buf, frames[i], expect) == 0);
            if (n != (ssize_t)expect) break;
            IPC_ASSERT(send(sv[0], frames[i], expect, MSG_NOSIGNAL) == (ssize_t)expect);
        }
    } else {
        const char *frames[] = { "AAAAA", "BBBBBBBBBBB", "C" };
        for (int i = 0; i < 3; ++i) {
            ssize_t n = recv(sv[0], buf, sizeof(buf), 0);
            IPC_ASSERT(n > 0 && memcmp(buf, frames[i], (size_t)n) == 0);
            IPC_ASSERT(send(sv[0], buf, (size_t)n, MSG_NOSIGNAL) == n);
        }
    }
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "%s child status=%d", label, st);
    close(sv[0]);
    (void)ipc_test_end();
    return;
cleanup:
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    (void)ipc_test_end();
}

static void test_named(int abstract)
{
    ipc_test_begin(abstract ? "M09 abstract AF_UNIX + SO_PEERCRED"
                            : "M09 pathname AF_UNIX + SO_PEERCRED");
    char dir[64] = { 0 };
    char path[128] = { 0 };
    char absname[96];
    int lfd = -1;
    int cfd = -1;

    if (abstract) {
        ipc_lab_unique_name(absname, sizeof(absname), "abs");
        snprintf(path, sizeof(path), "%s", absname);
    } else {
        if (ipc_lab_temp_dir(dir, sizeof(dir)) == NULL) {
            IPC_SKIP("mkdtemp 失败: %s", ipc_last_error_string());
        }
        snprintf(path, sizeof(path), "%s/test.sock", dir);
    }
    lfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    IPC_ASSERT(lfd >= 0);
    int rc = abstract
        ? ipc_unix_bind_abstract(lfd, path, strlen(path))
        : ipc_unix_bind_path(lfd, path);
    IPC_ASSERT(rc == 0);
    IPC_ASSERT(ipc_unix_listen(lfd, 4) == 0);

    const char *args[] = { path, abstract ? "1" : "0", NULL };
    pid_t pid = ipc_harness_spawn("named", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    cfd = ipc_unix_accept4(lfd);
    IPC_ASSERT(cfd >= 0);
    struct ucred peer;
    IPC_ASSERT(ipc_peer_cred(cfd, &peer) == 0 && peer.pid == pid);
    char buf[16] = { 0 };
    IPC_ASSERT(recv(cfd, buf, 5, 0) == 5 && memcmp(buf, "HELLO", 5) == 0);
    IPC_ASSERT(send(cfd, "WORLD", 5, MSG_NOSIGNAL) == 5);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    close(cfd); cfd = -1;
    close(lfd); lfd = -1;
    if (!abstract) ipc_lab_cleanup_temp_dir(dir);
    (void)ipc_test_end();
    return;
cleanup:
    if (cfd >= 0) close(cfd);
    if (lfd >= 0) close(lfd);
    ipc_lab_cleanup_temp_dir(dir);
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "pair") == 0) {
            int sock, type;
            ipc_lab_parse_int(argv[3], &sock);
            ipc_lab_parse_int(argv[4], &type);
            return child_pair(sock, type);
        }
        if (strcmp(argv[2], "named") == 0) {
            int abs;
            ipc_lab_parse_int(argv[4], &abs);
            return child_named_client(argv[3], abs);
        }
        return 99;
    }

    test_pair_type(SOCK_STREAM, "M09 AF_UNIX STREAM");
    test_pair_type(SOCK_DGRAM, "M09 AF_UNIX DGRAM (可靠保界)");
    test_pair_type(SOCK_SEQPACKET, "M09 AF_UNIX SEQPACKET");
    test_named(0);
    test_named(1);
    return ipc_test_cumulative_failed > 0 ? 1 : 0;
}
