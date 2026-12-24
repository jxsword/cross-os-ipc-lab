/*
 * M06 Winsock TCP/UDP loopback (IPv4 + IPv6). The parent owns the listening
 * sockets (system-assigned ports) and passes them to the server child through
 * an inherited handle list; the client learns the port on the command line.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"
#include "ipc_lab/winsock_ipc.h"

static DWORD g_err = 0;
static struct sockaddr_in g_udp_child;

static BOOL wait_readable(SOCKET s, DWORD timeout_ms, DWORD *err_out)
{
    fd_set fds;
    struct timeval tv;
    int rc;

    FD_ZERO(&fds);
    FD_SET(s, &fds);
    tv.tv_sec = (long)(timeout_ms / 1000);
    tv.tv_usec = (long)((timeout_ms % 1000) * 1000);
    rc = select((int)s + 1, &fds, NULL, NULL, &tv);
    if (rc == 0) {
        if (err_out != NULL) {
            *err_out = WSAETIMEDOUT;
        }
        return FALSE;
    }
    if (rc == SOCKET_ERROR) {
        if (err_out != NULL) {
            *err_out = (DWORD)WSAGetLastError();
        }
        return FALSE;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return TRUE;
}

static BOOL send_all(SOCKET s, const void *buf, int len, DWORD timeout_ms,
                     DWORD *err)
{
    const unsigned char *p = (const unsigned char *)buf;
    int off = 0;

    while (off < len) {
        int n = send(s, (const char *)(p + off), len - off, 0);

        if (n == SOCKET_ERROR) {
            DWORD code = (DWORD)WSAGetLastError();

            if (code != WSAEWOULDBLOCK) {
                *err = code;
                return FALSE;
            }
            if (!wait_readable(s, timeout_ms, err)) {
                return FALSE;
            }
            continue;
        }
        if (n == 0) {
            *err = WSAECONNRESET;
            return FALSE;
        }
        off += n;
    }
    *err = ERROR_SUCCESS;
    return TRUE;
}

static BOOL recv_exact(SOCKET s, void *buf, int len, DWORD timeout_ms,
                       DWORD *err)
{
    unsigned char *p = (unsigned char *)buf;
    int off = 0;

    while (off < len) {
        int n = recv(s, (char *)(p + off), len - off, 0);

        if (n == SOCKET_ERROR) {
            DWORD code = (DWORD)WSAGetLastError();

            if (code != WSAEWOULDBLOCK) {
                *err = code;
                return FALSE;
            }
            if (!wait_readable(s, timeout_ms, err)) {
                return FALSE;
            }
            continue;
        }
        if (n == 0) {
            *err = WSAECONNRESET;
            return FALSE;
        }
        off += n;
    }
    *err = ERROR_SUCCESS;
    return TRUE;
}

static BOOL write_frame(SOCKET s, const unsigned char *payload, DWORD len,
                        DWORD timeout_ms, DWORD *err)
{
    unsigned char lb[4];
    DWORD i;

    lb[0] = (unsigned char)(len & 0xFF);
    lb[1] = (unsigned char)((len >> 8) & 0xFF);
    lb[2] = (unsigned char)((len >> 16) & 0xFF);
    lb[3] = (unsigned char)((len >> 24) & 0xFF);
    for (i = 0; i < 4; i++) {
        if (!send_all(s, lb + i, 1, timeout_ms, err)) {
            return FALSE;
        }
    }
    return send_all(s, payload, (int)len, timeout_ms, err);
}

static BOOL read_frame(SOCKET s, unsigned char *payload, DWORD max_len,
                       DWORD timeout_ms, DWORD *len_out, DWORD *err)
{
    unsigned char lb[4];
    DWORD len;
    DWORD i;

    if (!recv_exact(s, lb, 4, timeout_ms, err)) {
        return FALSE;
    }
    len = (DWORD)lb[0] | ((DWORD)lb[1] << 8) | ((DWORD)lb[2] << 16) |
          ((DWORD)lb[3] << 24);
    if (len == 0 || len > max_len) {
        *err = ERROR_INVALID_DATA;
        return FALSE;
    }
    if (!recv_exact(s, payload, (int)len, timeout_ms, err)) {
        return FALSE;
    }
    *len_out = len;
    return TRUE;
}

/* ------------------------------------------------------------------------- */
/* Child roles                                                               */
/* ------------------------------------------------------------------------- */

static int child_tcp_server(int argc, wchar_t **argv)
{
    SOCKET listen_sock;
    SOCKET client;
    DWORD err = 0;
    int round;

    if (argc < 4) {
        return 2;
    }
    listen_sock = (SOCKET)(ULONG_PTR)wcstoull(argv[3], NULL, 10);
    if (listen_sock == INVALID_SOCKET || listen_sock == 0) {
        return 20;
    }
    client = ipc_tcp_accept(listen_sock, 10000, &err);
    if (client == INVALID_SOCKET) {
        return 21;
    }
    for (round = 0; round < 5; round++) {
        DWORD len = 0;
        unsigned char buf[4096];

        if (!read_frame(client, buf, sizeof(buf), 10000, &len, &err)) {
            closesocket(client);
            return 22;
        }
        if (!write_frame(client, buf, len, 10000, &err)) {
            closesocket(client);
            return 23;
        }
    }
    shutdown(client, SD_BOTH);
    closesocket(client);
    closesocket(listen_sock);
    return 0;
}

static int child_tcp_client(int argc, wchar_t **argv)
{
    SOCKET s;
    DWORD err = 0;
    WORD port;
    int family;
    int round;

    if (argc < 5) {
        return 2;
    }
    family = (wcscmp(argv[3], L"v6") == 0) ? AF_INET6 : AF_INET;
    port = (WORD)wcstoul(argv[4], NULL, 10);
    s = ipc_tcp_connect(family, port, 10000, &err);
    if (s == INVALID_SOCKET) {
        return 20;
    }
    for (round = 0; round < 5; round++) {
        DWORD len = (round % 3 == 0) ? 7u : ((round % 3 == 1) ? 1000u : 4096u);
        DWORD echo_len = 0;
        unsigned char payload[4096];
        DWORD i;

        for (i = 0; i < len; i++) {
            payload[i] = (unsigned char)((i * 23u + round) & 0xFFu);
        }
        if (!write_frame(s, payload, len, 10000, &err)) {
            closesocket(s);
            return 21;
        }
        if (!read_frame(s, payload, sizeof(payload), 10000, &echo_len, &err)) {
            closesocket(s);
            return 22;
        }
        if (echo_len != len) {
            closesocket(s);
            return 23;
        }
        for (i = 0; i < len; i++) {
            if (payload[i] != (unsigned char)((i * 23u + round) & 0xFFu)) {
                closesocket(s);
                return 24;
            }
        }
    }
    shutdown(s, SD_BOTH);
    closesocket(s);
    return 0;
}

static int child_udp_server(int argc, wchar_t **argv)
{
    HANDLE dbg = CreateFileW(L"C:\\Users\\ysm\\AppData\\Local\\Temp\\opencode\\udp_srv_dbg.txt",
                            GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    SOCKET s;
    DWORD err = 0;
    int round;

    if (argc < 4) {
        return 2;
    }
    s = (SOCKET)(ULONG_PTR)wcstoull(argv[3], NULL, 10);
    if (s == INVALID_SOCKET || s == 0) {
        return 20;
    }
    IPC_UNUSED(err);
    for (round = 0; round < 6; round++) {
        unsigned char buf[70000];
        struct sockaddr_in from;
        int from_len = sizeof(from);
        int n = recvfrom(s, (char *)buf, (int)sizeof(buf), 0,
                         (struct sockaddr *)&from, &from_len);

        if (n <= 0) {
            closesocket(s);
            return 21;
        }
        if (n > 65507) {
            closesocket(s);
            return 22;
        }
        if (sendto(s, (const char *)buf, n, 0,
                   (const struct sockaddr *)&from, from_len) == SOCKET_ERROR) {
            closesocket(s);
            return 23;
        }
        if (dbg != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            char line[32];
            int len = snprintf(line, sizeof(line), "round %d echoed\n", round);

            SetFilePointer(dbg, 0, NULL, FILE_END);
            WriteFile(dbg, line, (DWORD)len, &written, NULL);
        }
    }
    if (dbg != INVALID_HANDLE_VALUE) {
        DWORD written = 0;

        SetFilePointer(dbg, 0, NULL, FILE_END);
        WriteFile(dbg, "child exiting\n", 14, &written, NULL);
        CloseHandle(dbg);
    }
    closesocket(s);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    WSADATA wsa;

    if (argc < 3) {
        return 2;
    }
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return 40;
    }
    if (wcscmp(argv[2], L"tcp_server") == 0) {
        return child_tcp_server(argc, argv);
    }
    if (wcscmp(argv[2], L"tcp_client") == 0) {
        return child_tcp_client(argc, argv);
    }
    if (wcscmp(argv[2], L"udp_server") == 0) {
        return child_udp_server(argc, argv);
    }
    ipc_out("test_winsock_ipc: unknown child role %ls\n", argv[2]);
    return 2;
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                              */
/* ------------------------------------------------------------------------- */

static void tcp_loopback(int family, const wchar_t *family_arg)
{
    SOCKET listen_sock = INVALID_SOCKET;
    WORD port = 0;
    HANDLE inherit[1];
    ipc_child_process server;
    ipc_child_process client;
    wchar_t server_args[256];
    wchar_t client_args[256];
    DWORD err = 0;
    DWORD code = 0;

    ZeroMemory(&server, sizeof(server));
    ZeroMemory(&client, sizeof(client));
    listen_sock = ipc_tcp_listen(family, &port, &err);
    if (!IPC_ASSERT_MSG(listen_sock != INVALID_SOCKET,
                        "ipc_tcp_listen(%ls) failed: WSA %lu (%ls)",
                        family_arg, (unsigned long)err,
                        ipc_format_wsa((int)err))) {
        goto cleanup;
    }
    inherit[0] = (HANDLE)listen_sock;
    swprintf(server_args, IPC_ARRAYSIZE(server_args), L"--child tcp_server %llu",
             (unsigned long long)(ULONG_PTR)listen_sock);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, server_args, inherit, 1, &server, &err),
                        "spawn tcp server failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    swprintf(client_args, IPC_ARRAYSIZE(client_args), L"--child tcp_client %ls %lu",
             family_arg, (unsigned long)port);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, client_args, NULL, 0, &client, &err),
                        "spawn tcp client failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client, 15000, &code, &err),
                        "tcp %ls client did not exit: err=%lu", family_arg,
                        (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0,
                   "tcp %ls client failed: exit=%lu (20=connect, 21=write, "
                   "22=read, 23=len, 24=content)", family_arg,
                   (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "tcp %ls server did not exit: err=%lu", family_arg,
                        (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0,
                   "tcp %ls server failed: exit=%lu (21=accept, 22=read, "
                   "23=write)", family_arg, (unsigned long)code);

cleanup:
    if (listen_sock != INVALID_SOCKET) {
        closesocket(listen_sock);
    }
    ipc_child_close(&server);
    ipc_child_close(&client);
}

static void udp_loopback(void)
{
    SOCKET s = INVALID_SOCKET;
    SOCKET s_child = INVALID_SOCKET;
    HANDLE inherit[1];
    ipc_child_process server;
    wchar_t server_args[256];
    DWORD err = 0;
    DWORD code = 0;
    int round;

    ZeroMemory(&server, sizeof(server));
    if (!IPC_ASSERT_MSG(ipc_udp_bind(&s, AF_INET, &err),
                        "ipc_udp_bind(parent) failed: WSA %lu (%ls)",
                        (unsigned long)err, ipc_format_wsa((int)err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_udp_bind(&s_child, AF_INET, &err),
                        "ipc_udp_bind(child) failed: WSA %lu (%ls)",
                        (unsigned long)err, ipc_format_wsa((int)err))) {
        goto cleanup;
    }
    {
        /* The child listens on its own socket; the parent sends to the
         * child's loopback endpoint and receives the echo on its own. */
        struct sockaddr_in child_addr;
        int child_len = (int)sizeof(child_addr);

        ZeroMemory(&child_addr, sizeof(child_addr));
        child_addr.sin_family = AF_INET;
        child_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (getsockname(s_child, (struct sockaddr *)&child_addr, &child_len) ==
            SOCKET_ERROR) {
            IPC_ASSERT_MSG(FALSE, "getsockname(child udp) failed: WSA %lu",
                           (unsigned long)WSAGetLastError());
            goto cleanup;
        }
        g_udp_child = child_addr;
    }
    inherit[0] = (HANDLE)s_child;
    swprintf(server_args, IPC_ARRAYSIZE(server_args), L"--child udp_server %llu",
             (unsigned long long)(ULONG_PTR)s_child);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, server_args, inherit, 1, &server, &err),
                        "spawn udp server failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    for (round = 0; round < 6; round++) {
        unsigned char msg[2048];
        unsigned char reply[2048];
        struct sockaddr_in from;
        int from_len = (int)sizeof(from);
        int expect = (round % 3 == 0) ? 7 : ((round % 3 == 1) ? 1400 : 2000);
        int n;
        int i;

        for (i = 0; i < (int)sizeof(msg); i++) {
            msg[i] = (unsigned char)((i * 29u + round) & 0xFFu);
        }
        if (sendto(s, (const char *)msg, expect, 0,
                   (const struct sockaddr *)&g_udp_child,
                   (int)sizeof(g_udp_child)) == SOCKET_ERROR) {
            IPC_ASSERT_MSG(FALSE, "udp sendto failed: WSA %lu",
                          (unsigned long)WSAGetLastError());
            goto cleanup;
        }
        ZeroMemory(&from, sizeof(from));
        n = recvfrom(s, (char *)reply, (int)sizeof(reply), 0,
                     (struct sockaddr *)&from, &from_len);
        if (n == SOCKET_ERROR) {
            ipc_out("udp: recvfrom failed WSA %lu\n",
                    (unsigned long)WSAGetLastError());
        }
        if (!IPC_ASSERT_MSG(n == expect, "udp round %d echo length=%d (expected %d)",
                            round, n, expect)) {
            goto cleanup;
        }
        for (i = 0; i < n; i++) {
            if (reply[i] != msg[i]) {
                IPC_ASSERT_MSG(FALSE, "udp round %d byte %d mismatch", round, i);
                goto cleanup;
            }
        }
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "udp server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "udp server failed: exit=%lu (21=recv, 22=size, 23=send)",
                   (unsigned long)code);

cleanup:
    if (s != INVALID_SOCKET) {
        closesocket(s);
    }
    if (s_child != INVALID_SOCKET) {
        closesocket(s_child);
    }
    ipc_child_close(&server);
}

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_winsock_ipc", argc, argv);
    tcp_loopback(AF_INET, L"v4");
    g_err = 0;
    {
        SOCKET v6 = ipc_tcp_listen(AF_INET6, NULL, &g_err);

        if (v6 == INVALID_SOCKET) {
            IPC_SKIP_FMT("IPv6 loopback unavailable on this host: WSA %lu (%ls)",
                         (unsigned long)g_err, ipc_format_wsa((int)g_err));
        } else {
            closesocket(v6);
            tcp_loopback(AF_INET6, L"v6");
        }
    }
    udp_loopback();
    return ipc_test_finish();
}
