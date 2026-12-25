/*
 * S1 步骤2 M06: AF_UNIX 测试（§6）。
 *   - socketpair stream 读写；DGRAM 数据报边界保持
 *   - 具名 bind/connect（dgram sendto/recvfrom、stream listen/accept）
 *   - SCM_RIGHTS 传 fd：同进程 socketpair + 跨进程 listener
 *   - LOCAL_PEERPID/LOCAL_PEERCRED 对端身份：父子双向断言 pid/uid
 *     （SDK 26 无 LOCAL_PEEREID/struct unpcbid，调研档问题 #2 证据）
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/af_unix_ipc.h"
#include "ipc_lab/test.h"

#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>

static void test_socketpair_stream_rw(void)
{
    int sv[2] = {-1, -1};
    const char msg[] = "uds-stream-中文-0123456789";
    char buf[64];

    IPC_ASSERT(ipc_unix_socketpair_stream(sv) == 0);
    IPC_ASSERT(ipc_write_full(sv[0], msg, sizeof(msg)) == 0);
    IPC_ASSERT(ipc_read_full(sv[1], buf, sizeof(msg)) == 0);
    IPC_ASSERT(memcmp(buf, msg, sizeof(msg)) == 0);
    close(sv[0]);
    close(sv[1]);
}

static void test_socketpair_dgram_boundaries(void)
{
    int sv[2] = {-1, -1};
    char m1[64], m2[128], m3[32];
    char buf[256];
    ssize_t n;

    memset(m1, 'A', sizeof(m1));
    memset(m2, 'B', sizeof(m2));
    memset(m3, 'C', sizeof(m3));
    IPC_ASSERT(ipc_unix_socketpair_dgram(sv) == 0);
    IPC_ASSERT(ipc_write_full(sv[0], m1, sizeof(m1)) == 0);
    IPC_ASSERT(ipc_write_full(sv[0], m2, sizeof(m2)) == 0);
    IPC_ASSERT(ipc_write_full(sv[0], m3, sizeof(m3)) == 0);

    n = recv(sv[1], buf, sizeof(buf), 0);
    IPC_ASSERT_MSG(n == (ssize_t)sizeof(m1), "dgram1 len=%zd", n);
    IPC_ASSERT(memcmp(buf, m1, sizeof(m1)) == 0);
    n = recv(sv[1], buf, sizeof(buf), 0);
    IPC_ASSERT_MSG(n == (ssize_t)sizeof(m2), "dgram2 len=%zd", n);
    IPC_ASSERT(memcmp(buf, m2, sizeof(m2)) == 0);
    n = recv(sv[1], buf, sizeof(buf), 0);
    IPC_ASSERT_MSG(n == (ssize_t)sizeof(m3), "dgram3 len=%zd", n);
    IPC_ASSERT(memcmp(buf, m3, sizeof(m3)) == 0);
    close(sv[0]);
    close(sv[1]);
}

static void test_named_dgram_sendto_recvfrom(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX];
    int srv = -1;
    int cli = -1;
    struct sockaddr_un peer;
    socklen_t peerlen = sizeof(peer);
    const char msg[] = "named-dgram-中文";
    char buf[128];
    ssize_t n;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "UDS") == 0);
    snprintf(path, sizeof(path), "%s/dgram.sock", dir);
    srv = ipc_unix_bind_dgram(path);
    IPC_ASSERT_MSG(srv >= 0, "bind dgram failed: %s", ipc_format_last_errno());
    if (srv < 0) {
        goto cleanup;
    }
    cli = socket(AF_UNIX, SOCK_DGRAM, 0);
    IPC_ASSERT(cli >= 0);
    if (cli < 0) {
        goto cleanup;
    }
    IPC_ASSERT(ipc_unix_dgram_send_to(cli, path, msg, strlen(msg) + 1) == 0);
    n = recvfrom(srv, buf, sizeof(buf), 0, (struct sockaddr *)&peer, &peerlen);
    IPC_ASSERT_MSG(n == (ssize_t)(strlen(msg) + 1), "recvfrom len=%zd", n);
    IPC_ASSERT(memcmp(buf, msg, strlen(msg) + 1) == 0);

cleanup:
    if (srv >= 0) {
        close(srv);
    }
    if (cli >= 0) {
        close(cli);
    }
    ipc_delete_tree(dir);
}

static void test_scm_rights_socketpair(void)
{
    int sv[2] = {-1, -1};
    int fd = -1;
    int rfd = -1;
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX];
    const char content[] = "SCM_RIGHTS-in-process";
    char buf[64];
    FILE *f;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "SCM") == 0);
    snprintf(path, sizeof(path), "%s/payload.txt", dir);
    f = fopen(path, "w");
    IPC_ASSERT(f != NULL);
    if (f != NULL) {
        fputs(content, f);
        fclose(f);
    }

    IPC_ASSERT(ipc_unix_socketpair_stream(sv) == 0);
    fd = open(path, O_RDONLY);
    IPC_ASSERT(fd >= 0);
    if (fd >= 0) {
        IPC_ASSERT(ipc_unix_send_fd(sv[0], fd) == 0);
        close(fd);
        fd = -1;
    }
    IPC_ASSERT(ipc_unix_recv_fd(sv[1], &rfd) == 0);
    IPC_ASSERT(rfd >= 0);
    if (rfd >= 0) {
        IPC_ASSERT(ipc_read_full(rfd, buf, strlen(content)) == 0);
        IPC_ASSERT(memcmp(buf, content, strlen(content)) == 0);
        close(rfd);
    }
    close(sv[0]);
    close(sv[1]);
    ipc_delete_tree(dir);
}

static void test_scm_rights_cross_process(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX];
    char sockpath[IPC_LAB_PATH_MAX];
    char self[IPC_LAB_PATH_MAX];
    char content[64];
    char buf[128];
    char *argv[6];
    ipc_child_process child;
    int code = -1;
    int lfd = -1;
    int afd = -1;
    int rfd = -1;
    size_t len;
    FILE *f;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "SCMX") == 0);
    snprintf(path, sizeof(path), "%s/payload.txt", dir);
    snprintf(sockpath, sizeof(sockpath), "%s/relay.sock", dir);
    snprintf(content, sizeof(content), "scm-x-%llu", (unsigned long long)ipc_now_ms());
    f = fopen(path, "w");
    IPC_ASSERT(f != NULL);
    if (f != NULL) {
        fputs(content, f);
        fclose(f);
    }
    len = strlen(content);

    lfd = ipc_unix_listen_stream(sockpath, 1);
    IPC_ASSERT_MSG(lfd >= 0, "listen failed: %s", ipc_format_last_errno());
    if (lfd < 0) {
        goto cleanup;
    }

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "fd_sender";
    argv[3] = sockpath;
    argv[4] = path;
    argv[5] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    afd = ipc_unix_accept(lfd);
    IPC_ASSERT_MSG(afd >= 0, "accept failed: %s", ipc_format_last_errno());
    if (afd < 0) {
        goto cleanup;
    }
    IPC_ASSERT(ipc_unix_recv_fd(afd, &rfd) == 0);
    IPC_ASSERT(rfd >= 0);
    if (rfd >= 0) {
        IPC_ASSERT(ipc_read_full(rfd, buf, len) == 0);
        IPC_ASSERT(memcmp(buf, content, len) == 0);
        close(rfd);
        rfd = -1;
    }
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d errno=%s", code, ipc_format_last_errno());

cleanup:
    if (afd >= 0) {
        close(afd);
    }
    if (lfd >= 0) {
        close(lfd);
    }
    ipc_delete_tree(dir);
}

static void test_peer_identity_cross_process(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char sockpath[IPC_LAB_PATH_MAX];
    char self[IPC_LAB_PATH_MAX];
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    int lfd = -1;
    int afd = -1;
    pid_t pid = -1;
    uid_t uid = 0;
    gid_t gid = 0;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "ID") == 0);
    snprintf(sockpath, sizeof(sockpath), "%s/id.sock", dir);
    lfd = ipc_unix_listen_stream(sockpath, 1);
    IPC_ASSERT_MSG(lfd >= 0, "listen failed: %s", ipc_format_last_errno());
    if (lfd < 0) {
        goto cleanup;
    }

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "unix_identify";
    argv[3] = sockpath;
    argv[4] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    afd = ipc_unix_accept(lfd);
    IPC_ASSERT(afd >= 0);
    if (afd < 0) {
        goto cleanup;
    }
    /* ack 字节协议：子进程保持连接直至父进程完成 LOCAL_PEERPID 查询，避免对端退出竞态。 */
    IPC_ASSERT(ipc_unix_peer_ids(afd, &pid, &uid, &gid) == 0);
    IPC_ASSERT_MSG(pid == child.pid, "peer pid=%d child pid=%d", (int)pid, (int)child.pid);
    IPC_ASSERT(uid == getuid());
    {
        char ack = 'A';

        IPC_ASSERT(ipc_write_full(afd, &ack, 1) == 0);
    }
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d", code);

cleanup:
    if (afd >= 0) {
        close(afd);
    }
    if (lfd >= 0) {
        close(lfd);
    }
    ipc_delete_tree(dir);
}

static const ipc_test_case g_cases[] = {
    {"socketpair_stream_rw", test_socketpair_stream_rw},
    {"socketpair_dgram_boundaries", test_socketpair_dgram_boundaries},
    {"named_dgram_sendto_recvfrom", test_named_dgram_sendto_recvfrom},
    {"scm_rights_socketpair", test_scm_rights_socketpair},
    {"scm_rights_cross_process", test_scm_rights_cross_process},
    {"peer_identity_cross_process", test_peer_identity_cross_process},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "fd_sender") == 0 && argc >= 5) {
        int sock = ipc_unix_connect_stream(argv[3]);
        int fd = open(argv[4], O_RDONLY);
        int rc = 0;

        if (sock < 0 || fd < 0) {
            if (sock >= 0) {
                close(sock);
            }
            if (fd >= 0) {
                close(fd);
            }
            return 2;
        }
        if (ipc_unix_send_fd(sock, fd) != 0) {
            rc = 3;
        }
        close(fd);
        close(sock);
        return rc;
    }
    if (strcmp(role, "unix_identify") == 0 && argc >= 4) {
        int fd = ipc_unix_connect_stream(argv[3]);
        pid_t pid = -1;
        uid_t uid = 0;
        gid_t gid = 0;
        int rc = 0;
        char c = 0;

        if (fd < 0) {
            return 2;
        }
        if (ipc_unix_peer_ids(fd, &pid, &uid, &gid) != 0) {
            rc = 3;
        } else if (pid != getppid()) {
            rc = 4;
        } else if (uid != getuid()) {
            rc = 5;
        }
        if (rc == 0) {
            /* 阻塞等父进程 ack（EOF 亦可），保持连接便于父进程完成对端身份查询 */
            if (read(fd, &c, 1) < 0) {
                rc = 6;
            }
        }
        close(fd);
        return rc;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_af_unix_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
