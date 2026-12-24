/*
 * M07 AF_UNIX SOCK_STREAM path-name sockets across two processes, plus
 * capability probes for SOCK_DGRAM / SOCK_SEQPACKET on this Windows build.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/af_unix_ipc.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child role: AF_UNIX server.                                               */
/* ------------------------------------------------------------------------- */

static int child_server(int argc, wchar_t **argv)
{
    HANDLE dbg = CreateFileW(L"C:\\Users\\ysm\\AppData\\Local\\Temp\\opencode\\afunix_srv_dbg.txt",
                            GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    SOCKET s;
    SOCKET client;
    DWORD err = 0;
    unsigned char buf[4096];
    int round;

    if (dbg != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        SetFilePointer(dbg, 0, NULL, FILE_END);
        WriteFile(dbg, "child entered\n", 14, &written, NULL);
        CloseHandle(dbg);
    }
    if (argc < 5) {
        return 2;
    }
    s = (SOCKET)(ULONG_PTR)wcstoull(argv[3], NULL, 10);
    if (s == INVALID_SOCKET || s == 0) {
        return 20;
    }
    client = ipc_afunix_accept(s, 10000, &err);
    if (client == INVALID_SOCKET) {
        return 21;
    }
    if (dbg != INVALID_HANDLE_VALUE) {
        DWORD written = 0;

        SetFilePointer(dbg, 0, NULL, FILE_END);
        WriteFile(dbg, "accepted\n", 9, &written, NULL);
    }
    for (round = 0; round < 5; round++) {
        unsigned char lb[4];
        DWORD got = 0;
        DWORD len;
        DWORD i;

        while (got < sizeof(lb)) {
            int n = recv(client, (char *)(lb + got), (int)(sizeof(lb) - got),
                         0);

            if (n == SOCKET_ERROR) {
                DWORD code = (DWORD)WSAGetLastError();

                if (code != WSAEWOULDBLOCK) {
                    closesocket(client);
                    closesocket(s);
                    return 22;
                }
                {
                    fd_set fds;
                    struct timeval tv;
                    int rc;

                    FD_ZERO(&fds);
                    FD_SET(client, &fds);
                    tv.tv_sec = 10;
                    tv.tv_usec = 0;
                    rc = select((int)client + 1, &fds, NULL, NULL, &tv);
                    if (rc == 0 || rc == SOCKET_ERROR) {
                        closesocket(client);
                        closesocket(s);
                        return 23;
                    }
                }
                continue;
            }
            if (n == 0) {
                closesocket(client);
                closesocket(s);
                return 24;
            }
            got += (DWORD)n;
        }
        len = (DWORD)lb[0] | ((DWORD)lb[1] << 8) | ((DWORD)lb[2] << 16) |
              ((DWORD)lb[3] << 24);
        if (len == 0 || len > sizeof(buf)) {
            closesocket(client);
            closesocket(s);
            return 25;
        }
        got = 0;
        while (got < len) {
            int n = recv(client, (char *)(buf + got), (int)(len - got),
                         0);

            if (n == SOCKET_ERROR) {
                DWORD code = (DWORD)WSAGetLastError();

                if (code != WSAEWOULDBLOCK) {
                    closesocket(client);
                    closesocket(s);
                    return 26;
                }
                {
                    fd_set fds;
                    struct timeval tv;
                    int rc;

                    FD_ZERO(&fds);
                    FD_SET(client, &fds);
                    tv.tv_sec = 10;
                    tv.tv_usec = 0;
                    rc = select((int)client + 1, &fds, NULL, NULL, &tv);
                    if (rc == 0 || rc == SOCKET_ERROR) {
                        closesocket(client);
                        closesocket(s);
                        return 27;
                    }
                }
                continue;
            }
            if (n == 0) {
                closesocket(client);
                closesocket(s);
                return 28;
            }
            got += (DWORD)n;
        }
        for (i = 0; i < len; i++) {
            if (buf[i] != (unsigned char)((i * 37u + round) & 0xFFu)) {
                closesocket(client);
                closesocket(s);
                return 29;
            }
        }
        lb[0] = (unsigned char)(len & 0xFF);
        lb[1] = (unsigned char)((len >> 8) & 0xFF);
        lb[2] = (unsigned char)((len >> 16) & 0xFF);
        lb[3] = (unsigned char)((len >> 24) & 0xFF);
        got = 0;
        while (got < sizeof(lb)) {
            int n = send(client, (const char *)(lb + got),
                        (int)(sizeof(lb) - got), 0);

            if (n == SOCKET_ERROR) {
                closesocket(client);
                closesocket(s);
                return 30;
            }
            got += (DWORD)n;
        }
        got = 0;
        while (got < len) {
            int n = send(client, (const char *)(buf + got), (int)(len - got),
                        0);

            if (n == SOCKET_ERROR) {
                closesocket(client);
                closesocket(s);
                return 31;
            }
            got += (DWORD)n;
        }
    }
    closesocket(client);
    closesocket(s);
    DeleteFileW((const wchar_t *)argv[4]);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    WSADATA wsa;

    if (argc < 3 || wcscmp(argv[2], L"server") != 0) {
        return 2;
    }
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return 40;
    }
    return child_server(argc, argv);
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                              */
/* ------------------------------------------------------------------------- */

/* Parent-side select wait so a dead child cannot hang the test. */
static BOOL afunix_wait(SOCKET s, DWORD timeout_ms, DWORD *err_out)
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

static void afunix_stream_cross_process(wchar_t *path_w, const char *path_u8)
{
    SOCKET s;
    SOCKET client;
    HANDLE inherit[1];
    ipc_child_process child;
    wchar_t args[512];
    DWORD err = 0;
    DWORD code = 0;
    int round;

    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_MSG(ipc_afunix_stream(&s, &err),
                        "socket(AF_UNIX, SOCK_STREAM) failed: WSA %lu (%ls)",
                        (unsigned long)err, ipc_format_wsa((int)err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_afunix_bind_listen(path_u8, s, &err),
                        "bind/listen on %ls failed: WSA %lu (%ls)",
                        path_w, (unsigned long)err, ipc_format_wsa((int)err))) {
        goto cleanup;
    }
    inherit[0] = (HANDLE)s;
    swprintf(args, IPC_ARRAYSIZE(args), L"--child server %llu %ls",
             (unsigned long long)(ULONG_PTR)s, path_w);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, inherit, 1, &child, &err),
                        "spawn afunix server failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    client = ipc_afunix_connect(path_u8, 10000, &err);
    if (!IPC_ASSERT_MSG(client != INVALID_SOCKET,
                        "connect to %ls failed: WSA %lu (%ls)",
                        path_w, (unsigned long)err, ipc_format_wsa((int)err))) {
        goto cleanup;
    }
    for (round = 0; round < 5; round++) {
        DWORD len = (round % 3 == 0) ? 7u : ((round % 3 == 1) ? 1000u : 4096u);
        unsigned char payload[4096];
        unsigned char lb[4];
        DWORD got = 0;
        DWORD i;

        for (i = 0; i < len; i++) {
            payload[i] = (unsigned char)((i * 37u + round) & 0xFFu);
        }
        lb[0] = (unsigned char)(len & 0xFF);
        lb[1] = (unsigned char)((len >> 8) & 0xFF);
        lb[2] = (unsigned char)((len >> 16) & 0xFF);
        lb[3] = (unsigned char)((len >> 24) & 0xFF);
        while (got < sizeof(lb)) {
            int n = send(client, (const char *)(lb + got),
                        (int)(sizeof(lb) - got), 0);

            if (n == SOCKET_ERROR) {
                IPC_ASSERT_MSG(FALSE, "afunix send prefix failed: WSA %lu",
                               (unsigned long)WSAGetLastError());
                goto cleanup;
            }
            got += (DWORD)n;
        }
        got = 0;
        while (got < len) {
            int n = send(client, (const char *)(payload + got),
                        (int)(len - got), 0);

            if (n == SOCKET_ERROR) {
                IPC_ASSERT_MSG(FALSE, "afunix send payload failed: WSA %lu",
                               (unsigned long)WSAGetLastError());
                goto cleanup;
            }
            got += (DWORD)n;
        }
        ZeroMemory(payload, sizeof(payload));
        got = 0;
        while (got < 4) {
            int n;

            if (!afunix_wait(client, 10000, &err)) {
                IPC_ASSERT_MSG(FALSE, "afunix recv prefix timeout");
                goto cleanup;
            }
            n = recv(client, (char *)(lb + got), (int)(4 - got), 0);

            if (n <= 0) {
                IPC_ASSERT_MSG(FALSE, "afunix recv prefix failed: WSA %lu",
                               (unsigned long)WSAGetLastError());
                goto cleanup;
            }
            got += (DWORD)n;
        }
        len = (DWORD)lb[0] | ((DWORD)lb[1] << 8) | ((DWORD)lb[2] << 16) |
              ((DWORD)lb[3] << 24);
        if (len > sizeof(payload)) {
            IPC_ASSERT_MSG(FALSE, "afunix echo length=%lu", (unsigned long)len);
            goto cleanup;
        }
        got = 0;
        while (got < len) {
            int n;

            if (!afunix_wait(client, 10000, &err)) {
                IPC_ASSERT_MSG(FALSE, "afunix recv payload timeout");
                goto cleanup;
            }
            n = recv(client, (char *)(payload + got), (int)(len - got), 0);

            if (n <= 0) {
                IPC_ASSERT_MSG(FALSE, "afunix recv payload failed: WSA %lu",
                               (unsigned long)WSAGetLastError());
                goto cleanup;
            }
            got += (DWORD)n;
        }
        for (i = 0; i < len; i++) {
            if (payload[i] != (unsigned char)((i * 37u + round) & 0xFFu)) {
                IPC_ASSERT_MSG(FALSE, "afunix echo byte %lu mismatch (round %d)",
                               (unsigned long)i, round);
                goto cleanup;
            }
        }
    }
    shutdown(client, SD_BOTH);
    closesocket(client);
    closesocket(s);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 15000, &code, &err),
                        "afunix server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0,
                   "afunix server failed: exit=%lu (22-29=IO, 30/31=echo send)",
                   (unsigned long)code);
    IPC_ASSERT_MSG(GetFileAttributesW(path_w) == INVALID_FILE_ATTRIBUTES,
                   "socket file %ls should be removed by the server", path_w);

cleanup:
    ipc_child_close(&child);
}

static void afunix_capability_probes(void)
{
    SOCKET s;
    DWORD err = 0;
    DWORD expected_dgram = 10047; /* WSAEPROVIDERNOTINITIALIZED variant seen: 10047 */
    DWORD expected_seqpacket = 10044;

    s = socket(AF_UNIX, SOCK_DGRAM, 0);
    ipc_out("probe: socket(AF_UNIX, SOCK_DGRAM) -> %p err=%lu (%ls)\n",
            (void *)s, (unsigned long)(s == INVALID_SOCKET ? WSAGetLastError() : 0),
            ipc_format_wsa((int)(s == INVALID_SOCKET ? WSAGetLastError() : 0)));
    if (s != INVALID_SOCKET) {
        closesocket(s);
    } else if ((DWORD)WSAGetLastError() != expected_dgram) {
        ipc_out("probe: SOCK_DGRAM error %lu differs from the documented 10047\n",
                (unsigned long)WSAGetLastError());
    }

    s = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    ipc_out("probe: socket(AF_UNIX, SOCK_SEQPACKET) -> %p err=%lu (%ls)\n",
            (void *)s, (unsigned long)(s == INVALID_SOCKET ? WSAGetLastError() : 0),
            ipc_format_wsa((int)(s == INVALID_SOCKET ? WSAGetLastError() : 0)));
    if (s != INVALID_SOCKET) {
        closesocket(s);
    } else if ((DWORD)WSAGetLastError() != expected_seqpacket) {
        ipc_out("probe: SOCK_SEQPACKET error %lu differs from the documented 10044\n",
                (unsigned long)WSAGetLastError());
    }
    IPC_UNUSED(err);
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t dir[512];
    wchar_t path_w[640];
    char path_u8[640];

    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_af_unix_ipc", argc, argv);
    {
        WSADATA wsa;

        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            IPC_SKIP_FMT("WSAStartup failed: WSA %lu", (unsigned long)WSAGetLastError());
        }
    }
    if (!IPC_ASSERT_WIN32(ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir),
                                             L"ipc-lab-afunix"))) {
        return ipc_test_finish();
    }
    swprintf(path_w, IPC_ARRAYSIZE(path_w), L"%ls\\af.s", dir);
    {
        int n = WideCharToMultiByte(CP_UTF8, 0, path_w, -1, path_u8,
                                   (int)sizeof(path_u8), NULL, NULL);

        if (n <= 0) {
            IPC_ASSERT_MSG(FALSE, "path conversion failed");
            ipc_delete_tree(dir);
            return ipc_test_finish();
        }
    }
    if (wcslen(path_w) + 1 > 108) {
        IPC_SKIP_FMT("AF_UNIX path too long for sockaddr_un: %ls", path_w);
    }
    afunix_stream_cross_process(path_w, path_u8);
    afunix_capability_probes();
    ipc_delete_tree(dir);
    return ipc_test_finish();
}
