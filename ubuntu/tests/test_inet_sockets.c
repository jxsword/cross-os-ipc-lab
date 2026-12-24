#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/inet_sockets.h"
#include "ipc_lab/test.h"
#include "ipc_lab/unix_sockets.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int child_tcp(int family, uint16_t port)
{
    int fd = ipc_inet_connect(family, port);
    if (fd < 0) return 10;
    size_t sizes[] = { 6, 16, 4096 };
    char buf[8192];
    for (int i = 0; i < 3; ++i) {
        for (size_t j = 0; j < sizes[i]; ++j) {
            buf[j] = (unsigned char)('A' + (j % 26));
        }
        if (ipc_inet_send_frame(fd, buf, sizes[i]) != 0) return 11;
    }
    for (int i = 0; i < 3; ++i) {
        ssize_t n = ipc_inet_recv_frame(fd, buf, sizeof(buf));
        if (n != (ssize_t)sizes[i]) return 12;
        for (size_t j = 0; j < sizes[i]; ++j) {
            if (buf[j] != (unsigned char)('A' + (j % 26))) return 13;
        }
    }
    close(fd);
    return 0;
}

static int child_udp(uint16_t port)
{
    ipc_log("CHILD", "UDP child start port=%u", (unsigned)port);
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return 20;
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) return 21;
    const char *frames[] = { "U1", "UDP-2", "third-datagram" };
    for (int i = 0; i < 3; ++i) {
        if (send(fd, frames[i], strlen(frames[i]), 0) != (ssize_t)strlen(frames[i])) return 22;
    }
    char buf[128];
    for (int i = 0; i < 3; ++i) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        ipc_log("CHILD", "UDP ack %d n=%zd errno=%s", i, n, ipc_last_error_string());
        if (n != 4 || memcmp(buf, "ACK!", 4) != 0) return 23;
    }
    /* Oversized datagram on connected UDP must be rejected (EMSGSIZE/EINVAL). */
    char *huge = calloc(1, 70000);
    if (huge == NULL) return 25;
    memset(huge, 'X', 70000);
    ssize_t n = send(fd, huge, 70000, MSG_DONTWAIT);
    int e = errno;
    free(huge);
    ipc_log("CHILD", "UDP 超长数据报 send=%zd errno=%s", n, ipc_format_errno(e));
    if (n >= 0 || (e != EMSGSIZE && e != EINVAL)) return 24;
    close(fd);
    return 0;
}

static void test_tcp(int family, const char *label)
{
    ipc_test_begin(label);
    uint16_t port = 0;
    int lfd = ipc_inet_listen(family, &port);
    if (lfd < 0) {
        IPC_SKIP("%s 回环监听不可用: %s", label, ipc_last_error_string());
    }
    char portstr[16], famstr[16];
    snprintf(portstr, sizeof(portstr), "%u", (unsigned)port);
    snprintf(famstr, sizeof(famstr), "%d", family);
    const char *args[] = { famstr, portstr, NULL };
    pid_t pid = ipc_harness_spawn("tcp", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    int cfd = ipc_unix_accept4(lfd); /* accept4 works for INET too */
    IPC_ASSERT(cfd >= 0);
    char buf[8192];
    const size_t sizes[] = { 6, 16, 4096 };
    struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
    IPC_ASSERT(setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
    for (int i = 0; i < 3; ++i) {
        ssize_t n = ipc_inet_recv_frame(cfd, buf, sizeof(buf));
        IPC_ASSERT(n == (ssize_t)sizes[i]);
        if (n == (ssize_t)sizes[i]) {
            for (size_t j = 0; j < sizes[i]; ++j) {
                if (buf[j] != (unsigned char)('A' + (j % 26))) {
                    IPC_ASSERT_MSG(0, "frame %d byte %zu mismatch", i, j);
                    break;
                }
            }
            IPC_ASSERT(ipc_inet_send_frame(cfd, buf, sizes[i]) == 0);
        }
    }
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "%s child status=%d", label, st);
    close(cfd);
    close(lfd);
    (void)ipc_test_end();
    return;
cleanup:
    if (lfd >= 0) close(lfd);
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "tcp") == 0) {
            int family, port;
            ipc_lab_parse_int(argv[3], &family);
            ipc_lab_parse_int(argv[4], &port);
            return child_tcp(family, (uint16_t)port);
        }
        if (strcmp(argv[2], "udp") == 0) {
            int port;
            ipc_lab_parse_int(argv[3], &port);
            return child_udp((uint16_t)port);
        }
        return 99;
    }

    test_tcp(AF_INET, "M10 AF_INET 回环 TCP");
    test_tcp(AF_INET6, "M10 AF_INET6 ::1 回环 TCP");

    ipc_test_begin("M10 AF_INET 回环 UDP");
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        IPC_SKIP("UDP socket 失败: %s", ipc_last_error_string());
    }
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    IPC_ASSERT(bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
    IPC_ASSERT(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
    socklen_t alen = sizeof(addr);
    IPC_ASSERT(getsockname(fd, (struct sockaddr *)&addr, &alen) == 0);
    uint16_t port = ntohs(addr.sin_port);
    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%u", (unsigned)port);
    const char *args[] = { portstr, NULL };
    pid_t pid = ipc_harness_spawn("udp", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    const char *expect[] = { "U1", "UDP-2", "third-datagram" };
    for (int i = 0; i < 3; ++i) {
        char buf[128];
        struct sockaddr_in peer;
        socklen_t plen = sizeof(peer);
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0,
                             (struct sockaddr *)&peer, &plen);
        IPC_ASSERT(n == (ssize_t)strlen(expect[i]) &&
                   memcmp(buf, expect[i], (size_t)n) == 0);
        IPC_ASSERT(sendto(fd, "ACK!", 4, 0,
                          (struct sockaddr *)&peer, plen) == 4);
    }
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    close(fd);
    return ipc_test_cumulative_failed > 0 ? 1 : 0;

cleanup:
    if (fd >= 0) close(fd);
    return ipc_test_end();
}
