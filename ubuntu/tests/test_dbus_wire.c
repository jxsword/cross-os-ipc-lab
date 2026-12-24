#include "ipc_lab/common.h"
#include "ipc_lab/dbus_wire.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static size_t ipc_align8(size_t n) { return (n + 7u) & ~(size_t)7u; }

static uint32_t ipc_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static ssize_t ipc_dbus_read_message(int fd, unsigned char *buf, size_t cap,
                                     int timeout_ms)
{
    if (ipc_lab_wait_readable(fd, timeout_ms) != 1) return -1;
    if (ipc_lab_read_exact(fd, buf, 16) != 16) return -1;
    uint32_t body_len = ipc_u32(buf + 4);
    uint32_t flen = ipc_u32(buf + 12);
    size_t body_off = ipc_align8(16 + (size_t)flen);
    size_t total = body_off + ipc_align8(4 + (size_t)body_len + 1);
    if (total > cap || total < 16) { errno = EMSGSIZE; return -1; }
    if (ipc_lab_read_exact(fd, buf + 16, total - 16) != (ssize_t)(total - 16)) return -1;
    return (ssize_t)total;
}

static int child_client(int sock)
{
    char guid[64] = { 0 };
    if (ipc_dbus_sasl_client(sock, guid, sizeof(guid)) != 0) return 10;
    if (strcmp(guid, "dbus-test-guid") != 0) return 11;

    ipc_dbus_msg call;
    memset(&call, 0, sizeof(call));
    call.type = IPC_DBUS_TYPE_METHOD_CALL;
    call.serial = 7;
    snprintf(call.path, sizeof(call.path), "/org/ipc/lab");
    snprintf(call.interface, sizeof(call.interface), "org.ipc.Lab");
    snprintf(call.member, sizeof(call.member), "Ping");
    snprintf(call.body, sizeof(call.body), "hello-dbus");
    call.body_len = strlen(call.body);
    unsigned char wire[1024];
    ssize_t n = ipc_dbus_message_encode(&call, wire, sizeof(wire));
    if (n <= 0 || (n % 8) != 0) return 12;
    if (ipc_lab_write_exact(sock, wire, (size_t)n) != n) return 13;

    n = ipc_dbus_read_message(sock, wire, sizeof(wire), 3000);
    if (n <= 0) return 14;
    ipc_dbus_msg reply;
    if (ipc_dbus_message_decode(wire, (size_t)n, &reply) != 0) return 15;
    if (reply.type != IPC_DBUS_TYPE_METHOD_RETURN || reply.reply_serial != 7 ||
        strcmp(reply.body, "pong-dbus") != 0 ||
        strcmp(reply.member, "PingReply") != 0) return 16;

    n = ipc_dbus_read_message(sock, wire, sizeof(wire), 3000);
    if (n <= 0) return 17;
    ipc_dbus_msg sig;
    if (ipc_dbus_message_decode(wire, (size_t)n, &sig) != 0) return 18;
    if (sig.type != IPC_DBUS_TYPE_SIGNAL || strcmp(sig.member, "Ready") != 0 ||
        strcmp(sig.body, "signal-payload") != 0) return 19;
    return 0;
}

static void test_wire(void)
{
    ipc_test_begin("M14 D-Bus SASL EXTERNAL + 最小线格式双进程自测");
    int sv[2] = { -1, -1 };
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        IPC_SKIP("socketpair 失败: %s", ipc_last_error_string());
    }
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", sv[1]);
    const char *args[] = { fdstr, NULL };
    pid_t pid = ipc_harness_spawn("client", args, sv[1], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(sv[1]);
    sv[1] = -1;

    IPC_ASSERT(ipc_dbus_sasl_server(sv[0], "dbus-test-guid") == 0);

    unsigned char wire[1024];
    ssize_t n = ipc_dbus_read_message(sv[0], wire, sizeof(wire), 3000);
    IPC_ASSERT(n > 0 && (n % 8) == 0);
    ipc_dbus_msg call;
    IPC_ASSERT(ipc_dbus_message_decode(wire, (size_t)n, &call) == 0);
    IPC_ASSERT(call.type == IPC_DBUS_TYPE_METHOD_CALL && call.serial == 7);
    IPC_ASSERT(strcmp(call.path, "/org/ipc/lab") == 0);
    IPC_ASSERT(strcmp(call.interface, "org.ipc.Lab") == 0);
    IPC_ASSERT(strcmp(call.member, "Ping") == 0);
    IPC_ASSERT(strcmp(call.body, "hello-dbus") == 0);

    ipc_dbus_msg reply;
    memset(&reply, 0, sizeof(reply));
    reply.type = IPC_DBUS_TYPE_METHOD_RETURN;
    reply.serial = 8;
    reply.reply_serial = call.serial;
    snprintf(reply.member, sizeof(reply.member), "PingReply");
    snprintf(reply.body, sizeof(reply.body), "pong-dbus");
    reply.body_len = strlen(reply.body);
    n = ipc_dbus_message_encode(&reply, wire, sizeof(wire));
    IPC_ASSERT(n > 0 && (n % 8) == 0);
    IPC_ASSERT(ipc_lab_write_exact(sv[0], wire, (size_t)n) == n);

    ipc_dbus_msg sig;
    memset(&sig, 0, sizeof(sig));
    sig.type = IPC_DBUS_TYPE_SIGNAL;
    sig.serial = 9;
    snprintf(sig.path, sizeof(sig.path), "/org/ipc/lab");
    snprintf(sig.member, sizeof(sig.member), "Ready");
    snprintf(sig.body, sizeof(sig.body), "signal-payload");
    sig.body_len = strlen(sig.body);
    n = ipc_dbus_message_encode(&sig, wire, sizeof(wire));
    IPC_ASSERT(n > 0 && (n % 8) == 0);
    IPC_ASSERT(ipc_lab_write_exact(sv[0], wire, (size_t)n) == n);

    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "dbus client status=%d", st);
    close(sv[0]);
    (void)ipc_test_end();
    return;
cleanup:
    if (sv[0] >= 0) close(sv[0]);
    if (sv[1] >= 0) close(sv[1]);
    (void)ipc_test_end();
}

static void test_binder(void)
{
    ipc_test_begin("M14 Binder /dev/binder 能力探针");
    if (ipc_dbus_binder_probe() != 0) {
        IPC_SKIP("/dev/binder 不存在: %s", ipc_last_error_string());
    }
    IPC_ASSERT(1);
    ipc_test_note("/dev/binder 存在（Android 专用 ABI，非桌面通用 IPC）");
    return;
cleanup:
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "client") == 0) {
        int sock;
        ipc_lab_parse_int(argv[3], &sock);
        return child_client(sock);
    }
    if (argc >= 3 && strcmp(argv[1], "--case") == 0 &&
        strcmp(argv[2], "binder") == 0) {
        test_binder();
        return ipc_test_end();
    }
    test_wire();
    return 0;
}
