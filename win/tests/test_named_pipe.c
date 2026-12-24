/*
 * M04 named pipes: byte mode, message mode with boundaries, multi-instance
 * serving, localized DACL and the client-impersonation privilege probe.
 *
 * Handshake protocol (race-free): the client exchanges framed rounds, then
 * writes a 4-byte zero marker and closes its end. The server reads the
 * marker with an exact-size read (which only completes after the client has
 * consumed every echo), then waits for the client to close before it
 * disconnects, so no buffered data can be lost.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/elevation.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/named_pipe.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static BOOL read_exact_n(HANDLE h, void *buf, DWORD n, DWORD timeout_ms, DWORD *err)
{
    unsigned char *p = (unsigned char *)buf;
    DWORD off = 0;

    while (off < n) {
        DWORD got = 0;
        DWORD w = WaitForSingleObject(h, timeout_ms);

        if (w != WAIT_OBJECT_0) {
            if (err != NULL) {
                *err = (w == WAIT_TIMEOUT) ? ERROR_IO_PENDING : GetLastError();
            }
            return FALSE;
        }
        if (!ReadFile(h, p + off, n - off, &got, NULL) || got == 0) {
            if (err != NULL) {
                *err = GetLastError();
            }
            return FALSE;
        }
        off += got;
    }
    if (err != NULL) {
        *err = ERROR_SUCCESS;
    }
    return TRUE;
}

static BOOL write_all_n(HANDLE h, const void *buf, DWORD n, DWORD *err)
{
    const unsigned char *p = (const unsigned char *)buf;
    DWORD off = 0;

    while (off < n) {
        DWORD got = 0;

        if (!WriteFile(h, p + off, n - off, &got, NULL) || got == 0) {
            if (err != NULL) {
                *err = GetLastError();
            }
            return FALSE;
        }
        off += got;
    }
    if (err != NULL) {
        *err = ERROR_SUCCESS;
    }
    return TRUE;
}

static BOOL write_frame(HANDLE h, const unsigned char *payload, DWORD len, DWORD *err)
{
    unsigned char lb[4];

    lb[0] = (unsigned char)(len & 0xFF);
    lb[1] = (unsigned char)((len >> 8) & 0xFF);
    lb[2] = (unsigned char)((len >> 16) & 0xFF);
    lb[3] = (unsigned char)((len >> 24) & 0xFF);
    if (!write_all_n(h, lb, sizeof(lb), err)) {
        return FALSE;
    }
    return write_all_n(h, payload, len, err);
}

static BOOL read_len_prefix(HANDLE h, DWORD timeout_ms, DWORD *len, DWORD *err)
{
    unsigned char lb[4];

    if (!read_exact_n(h, lb, sizeof(lb), timeout_ms, err)) {
        return FALSE;
    }
    *len = (DWORD)lb[0] | ((DWORD)lb[1] << 8) | ((DWORD)lb[2] << 16) | ((DWORD)lb[3] << 24);
    return TRUE;
}

static BOOL write_marker(HANDLE h, DWORD *err)
{
    unsigned char lb[4] = { 0, 0, 0, 0 };

    return write_all_n(h, lb, sizeof(lb), err);
}

/* After the client's done-marker nothing more is ever sent, so an overlapped
 * read can only complete when the client closes its end (EOF). */
static BOOL wait_client_gone(HANDLE hPipe, DWORD timeout_ms, DWORD *err_out)
{
    OVERLAPPED ov;
    unsigned char tmp[4096];
    DWORD got = 0;
    HANDLE ev;
    DWORD w;

    ZeroMemory(&ov, sizeof(ov));
    ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (ev == NULL) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return FALSE;
    }
    ov.hEvent = ev;
    SetLastError(0);
    if (!ReadFile(hPipe, tmp, sizeof(tmp), &got, &ov)) {
        DWORD code = GetLastError();

        if (code != ERROR_IO_PENDING) {
            CloseHandle(ev);
            if (err_out != NULL) {
                *err_out = (code == ERROR_NO_DATA || code == ERROR_BROKEN_PIPE)
                              ? ERROR_SUCCESS
                              : code;
            }
            return (code == ERROR_NO_DATA || code == ERROR_BROKEN_PIPE);
        }
    }
    w = WaitForSingleObject(ev, timeout_ms);
    if (w == WAIT_OBJECT_0) {
        GetOverlappedResult(hPipe, &ov, &got, TRUE);
        CloseHandle(ev);
        if (err_out != NULL) {
            *err_out = ERROR_SUCCESS;
        }
        return TRUE;
    }
    CancelIoEx(hPipe, &ov);
    WaitForSingleObject(ev, 1000);
    CloseHandle(ev);
    if (err_out != NULL) {
        *err_out = ERROR_TIMEOUT;
    }
    return FALSE;
}

/* ------------------------------------------------------------------------- */
/* Child roles                                                               */
/* ------------------------------------------------------------------------- */

static int child_server(int argc, wchar_t **argv)
{
    const wchar_t *name;
    DWORD pipe_mode;
    DWORD rounds;
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    DWORD err = 0;
    DWORD round;

    if (argc < 6) {
        return 2;
    }
    name = argv[3];
    pipe_mode = (wcscmp(argv[4], L"message") == 0)
                    ? PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE
                    : PIPE_TYPE_BYTE | PIPE_READMODE_BYTE;
    rounds = (DWORD)wcstoul(argv[5], NULL, 10);

    if (!ipc_named_pipe_server_create(name, PIPE_ACCESS_DUPLEX, pipe_mode, 1, NULL,
                                      &hPipe, &err)) {
        return 10;
    }
    if (!ipc_named_pipe_accept(hPipe, 10000, &err)) {
        CloseHandle(hPipe);
        return 11;
    }
    for (round = 0;; round++) {
        DWORD len = 0;
        unsigned char buf[4096];

        if (!read_len_prefix(hPipe, 10000, &len, &err)) {
            CloseHandle(hPipe);
            return 12;
        }
        if (len == 0) {
            break; /* done marker: the client consumed all echoes */
        }
        if (len > sizeof(buf)) {
            CloseHandle(hPipe);
            return 13;
        }
        if (!ipc_named_pipe_server_read_exact(hPipe, buf, len, 10000, &err)) {
            CloseHandle(hPipe);
            return 14;
        }
        if (!write_frame(hPipe, buf, len, &err)) {
            CloseHandle(hPipe);
            return 15;
        }
        if (round + 1 >= rounds) {
            break;
        }
    }
    if (!wait_client_gone(hPipe, 5000, &err)) {
        CloseHandle(hPipe);
        return 18;
    }
    if (!ipc_named_pipe_disconnect(hPipe, &err)) {
        CloseHandle(hPipe);
        return 16;
    }
    CloseHandle(hPipe);
    return 0;
}

static int child_client(int argc, wchar_t **argv)
{
    const wchar_t *name;
    DWORD rounds;
    BOOL big_last;
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    DWORD err = 0;
    DWORD round;
    unsigned char payload[5000];

    if (argc < 5) {
        return 2;
    }
    name = argv[3];
    rounds = (DWORD)wcstoul(argv[4], NULL, 10);
    big_last = (argc >= 6 && wcscmp(argv[5], L"big") == 0);

    if (!ipc_named_pipe_client_connect(name, GENERIC_READ | GENERIC_WRITE, 10000,
                                       &hPipe, &err)) {
        return 10;
    }
    for (round = 0; round < rounds; round++) {
        DWORD len;
        DWORD i;

        if (round == 4 && big_last) {
            len = 5000u; /* larger than the message server's small read buffer */
        } else {
            len = (round % 3 == 0) ? 7u : ((round % 3 == 1) ? 1000u : 4096u);
        }
        for (i = 0; i < len; i++) {
            payload[i] = (unsigned char)((i * 17u + round) & 0xFFu);
        }
        if (!write_frame(hPipe, payload, len, &err)) {
            CloseHandle(hPipe);
            return 11;
        }
        if (!read_len_prefix(hPipe, 10000, &len, &err)) {
            CloseHandle(hPipe);
            return 12;
        }
        if (len > sizeof(payload)) {
            CloseHandle(hPipe);
            return 13;
        }
        if (!ipc_named_pipe_client_read_exact(hPipe, payload, len, 10000, &err)) {
            wchar_t dbg[256];
            HANDLE df;
            swprintf(dbg, IPC_ARRAYSIZE(dbg),
                     L"client round %lu read_exact err=%lu\n",
                     (unsigned long)round, (unsigned long)err);
            df = CreateFileW(L"C:\\Users\\ysm\\AppData\\Local\\Temp\\opencode\\namedpipe_client_dbg.txt",
                            GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (df != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(df, dbg, (DWORD)(wcslen(dbg) * sizeof(wchar_t)), &written, NULL);
                CloseHandle(df);
            }
            CloseHandle(hPipe);
            return 14;
        }
        for (i = 0; i < len; i++) {
            if (payload[i] != (unsigned char)((i * 17u + round) & 0xFFu)) {
                CloseHandle(hPipe);
                return 15;
            }
        }
    }
    if (!write_marker(hPipe, &err)) {
        CloseHandle(hPipe);
        return 16;
    }
    CloseHandle(hPipe);
    return 0;
}

static void dacl_dbg(const wchar_t *msg, DWORD code)
{
    HANDLE dbg = CreateFileW(L"C:\\Users\\ysm\\AppData\\Local\\Temp\\opencode\\dacl_srv_dbg.txt",
                            GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (dbg != INVALID_HANDLE_VALUE) {
        wchar_t line[160];
        DWORD written = 0;
        DWORD size = 0;

        SetFilePointer(dbg, 0, NULL, FILE_END);
        swprintf(line, IPC_ARRAYSIZE(line), L"%ls err=%lu\n", msg, (unsigned long)code);
        WriteFile(dbg, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &written, NULL);
        CloseHandle(dbg);
        IPC_UNUSED(size);
    }
}

static int child_dacl_server(int argc, wchar_t **argv)
{
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    DWORD err = 0;
    unsigned char lb[4096];
    PSECURITY_DESCRIPTOR sd = NULL;
    SECURITY_ATTRIBUTES sa;

    if (argc < 5) {
        return 2;
    }
    if (!ipc_make_sd_from_sddl(argv[4], &sd, &err)) {
        dacl_dbg(L"parse failed", err);
        return 30;
    }
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = (DWORD)sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    sa.bInheritHandle = FALSE;
    if (!ipc_named_pipe_server_create(argv[3], PIPE_ACCESS_DUPLEX,
                                      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, &sa,
                                      &hPipe, &err)) {
        dacl_dbg(L"create failed", err);
        LocalFree(sd);
        return 10;
    }
    if (!ipc_named_pipe_accept(hPipe, 10000, &err)) {
        CloseHandle(hPipe);
        LocalFree(sd);
        return 12;
    }
    /* One framed echo, then the done marker. */
    {
        DWORD len = 0;
        if (!read_len_prefix(hPipe, 10000, &len, &err)) {
            CloseHandle(hPipe);
            LocalFree(sd);
            return 13;
        }
        if (len > sizeof(lb)) {
            CloseHandle(hPipe);
            LocalFree(sd);
            return 14;
        }
        if (!ipc_named_pipe_server_read_exact(hPipe, lb, len, 10000, &err)) {
            CloseHandle(hPipe);
            LocalFree(sd);
            return 15;
        }
        if (!write_frame(hPipe, lb, len, &err)) {
            CloseHandle(hPipe);
            LocalFree(sd);
            return 16;
        }
    }
    {
        unsigned char marker[4];
        if (!read_exact_n(hPipe, marker, sizeof(marker), 10000, &err)) {
            CloseHandle(hPipe);
            LocalFree(sd);
            return 25;
        }
        if (!wait_client_gone(hPipe, 5000, &err)) {
            CloseHandle(hPipe);
            LocalFree(sd);
            return 27;
        }
    }
    if (!ipc_named_pipe_disconnect(hPipe, &err)) {
        CloseHandle(hPipe);
        LocalFree(sd);
        return 17;
    }
    CloseHandle(hPipe);
    LocalFree(sd);
    return 0;
}

static int child_impersonation_server(int argc, wchar_t **argv)
{
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    DWORD err = 0;
    DWORD probe_err = 0;

    if (argc < 4) {
        return 2;
    }
    if (!ipc_named_pipe_server_create(argv[3], PIPE_ACCESS_DUPLEX,
                                      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, NULL,
                                      &hPipe, &err)) {
        return 10;
    }
    if (!ipc_named_pipe_accept(hPipe, 10000, &err)) {
        CloseHandle(hPipe);
        return 11;
    }
    /* Probe impersonation while the client is attached. */
    if (!ipc_named_pipe_impersonate_probe(hPipe, &probe_err)) {
        ipc_out("impersonation server: ImpersonateNamedPipeClient error=%lu (%ls)\n",
                (unsigned long)probe_err, ipc_format_win32(probe_err));
    }
    {
        unsigned char marker[4];
        if (!read_exact_n(hPipe, marker, sizeof(marker), 10000, &err)) {
            CloseHandle(hPipe);
            return 25;
        }
        if (!wait_client_gone(hPipe, 5000, &err)) {
            CloseHandle(hPipe);
            return 27;
        }
    }
    CloseHandle(hPipe);
    return probe_err == ERROR_SUCCESS ? 0 : (int)probe_err;
}

static int child_multi_server(int argc, wchar_t **argv)
{
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    DWORD err = 0;
    DWORD client_index;
    DWORD total_clients;
    DWORD served;

    if (argc < 6) {
        return 2;
    }
    client_index = (DWORD)wcstoul(argv[4], NULL, 10);
    total_clients = (DWORD)wcstoul(argv[5], NULL, 10);
    if (!ipc_named_pipe_server_create(argv[3], PIPE_ACCESS_DUPLEX,
                                      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 4, NULL,
                                      &hPipe, &err)) {
        return 10;
    }
    for (served = 0; served < total_clients; served++) {
        unsigned char lb[4096];
        DWORD len = 0;

        if (!ipc_named_pipe_accept(hPipe, 10000, &err)) {
            CloseHandle(hPipe);
            return 11;
        }
        /* Read the client's framed round (prefix + payload) and reply. */
        if (!read_len_prefix(hPipe, 10000, &len, &err)) {
            CloseHandle(hPipe);
            return 12;
        }
        if (len == 0 || len > sizeof(lb)) {
            CloseHandle(hPipe);
            return 13;
        }
        if (!ipc_named_pipe_server_read_exact(hPipe, lb, len, 10000, &err)) {
            CloseHandle(hPipe);
            return 14;
        }
        {
            if (!write_frame(hPipe, lb, len, &err)) {
                CloseHandle(hPipe);
                return 15;
            }
        }
        {
            unsigned char marker[4];
            if (!read_exact_n(hPipe, marker, sizeof(marker), 10000, &err)) {
                CloseHandle(hPipe);
                return 26;
            }
            if (!wait_client_gone(hPipe, 5000, &err)) {
                CloseHandle(hPipe);
                return 29;
            }
        }
        if (!ipc_named_pipe_disconnect(hPipe, &err)) {
            CloseHandle(hPipe);
            return 16;
        }
    }
    CloseHandle(hPipe);
    return 0;
}

static int child_message_server(int argc, wchar_t **argv)
{
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    DWORD err = 0;
    DWORD round;
    DWORD small_reads = 0;

    if (argc < 4) {
        return 2;
    }
    if (!ipc_named_pipe_server_create(argv[3], PIPE_ACCESS_DUPLEX,
                                      PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE, 1,
                                      NULL, &hPipe, &err)) {
        return 10;
    }
    if (!ipc_named_pipe_accept(hPipe, 10000, &err)) {
        CloseHandle(hPipe);
        return 11;
    }
    /* In message mode every WriteFile is a discrete message: the client
     * sends a 4-byte length message followed by the payload message. */
    for (round = 0; round < 4; round++) {
        unsigned char prefix[4];
        unsigned char buf[8192];
        DWORD len;
        DWORD i;

        if (!ipc_named_pipe_server_read_message(hPipe, prefix, sizeof(prefix), 10000,
                                                NULL, &err)) {
            CloseHandle(hPipe);
            return 12;
        }
        len = (DWORD)prefix[0] | ((DWORD)prefix[1] << 8) | ((DWORD)prefix[2] << 16) |
              ((DWORD)prefix[3] << 24);
        if (len == 0 || len > sizeof(buf)) {
            CloseHandle(hPipe);
            return 13;
        }
        if (!ipc_named_pipe_server_read_message(hPipe, buf, len, 10000, &i, &err)) {
            CloseHandle(hPipe);
            return 14;
        }
        if (i != len) {
            CloseHandle(hPipe);
            return 15;
        }
        for (i = 0; i < len; i++) {
            if (buf[i] != (unsigned char)((i * 17u + round) & 0xFFu)) {
                CloseHandle(hPipe);
                return 16;
            }
        }
        ipc_out("message server: round %lu verified %lu bytes\n",
                (unsigned long)round, (unsigned long)len);
        if (!ipc_named_pipe_server_write_message(hPipe, prefix, sizeof(prefix), &err) ||
            !ipc_named_pipe_server_write_message(hPipe, buf, len, &err)) {
            CloseHandle(hPipe);
            return 17;
        }
    }
    /* Small-buffer read of the large (5000-byte) message must report
     * ERROR_MORE_DATA; finish reading the same message, then echo it. */
    {
        unsigned char prefix[4];
        unsigned char small[8];
        DWORD more_bytes = 0;
        DWORD len;

        if (!ipc_named_pipe_server_read_message(hPipe, prefix, sizeof(prefix), 10000,
                                                NULL, &err)) {
            CloseHandle(hPipe);
            return 18;
        }
        len = (DWORD)prefix[0] | ((DWORD)prefix[1] << 8) | ((DWORD)prefix[2] << 16) |
              ((DWORD)prefix[3] << 24);
        if (!ipc_named_pipe_server_read_message(hPipe, small, sizeof(small), 10000,
                                                &more_bytes, &err)) {
            if (err == ERROR_MORE_DATA && len > sizeof(small)) {
                unsigned char whole[8192];
                DWORD got = 0;
                DWORD have = 0;
                DWORD i;

                small_reads = 1;
                ipc_out("message server: large message reported ERROR_MORE_DATA "
                        "(%lu bytes into small buffer, message is %lu bytes)\n",
                        (unsigned long)more_bytes, (unsigned long)len);
                memcpy(whole, small, sizeof(small));
                have = sizeof(small);
                /* Continue reading the same message until it is fully consumed. */
                while (have < len) {
                    DWORD want = len - have;
                    DWORD w = WaitForSingleObject(hPipe, 10000);

                    if (w != WAIT_OBJECT_0) {
                        break;
                    }
                    if (!ReadFile(hPipe, whole + have, want, &got, NULL) || got == 0) {
                        break;
                    }
                    have += got;
                }
                if (have != len) {
                    CloseHandle(hPipe);
                    return 19;
                }
                for (i = 0; i < len; i++) {
                    if (whole[i] != (unsigned char)((i * 17u + 4u) & 0xFFu)) {
                        CloseHandle(hPipe);
                        return 20;
                    }
                }
                if (!ipc_named_pipe_server_write_message(hPipe, prefix, sizeof(prefix),
                                                        &err) ||
                    !ipc_named_pipe_server_write_message(hPipe, whole, len, &err)) {
                    CloseHandle(hPipe);
                    return 21;
                }
            } else {
                CloseHandle(hPipe);
                return 22;
            }
        } else {
            CloseHandle(hPipe);
            return 23;
        }
    }
    {
        unsigned char marker[4];
        if (!read_exact_n(hPipe, marker, sizeof(marker), 10000, &err)) {
            CloseHandle(hPipe);
            return 23;
        }
        if (!wait_client_gone(hPipe, 5000, &err)) {
            CloseHandle(hPipe);
            return 24;
        }
    }
    if (!ipc_named_pipe_disconnect(hPipe, &err)) {
        CloseHandle(hPipe);
        return 25;
    }
    CloseHandle(hPipe);
    return small_reads == 1 ? 0 : 26;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3) {
        return 2;
    }
    if (wcscmp(argv[2], L"server") == 0) {
        return child_server(argc, argv);
    }
    if (wcscmp(argv[2], L"client") == 0) {
        return child_client(argc, argv);
    }
    if (wcscmp(argv[2], L"dacl_server") == 0) {
        return child_dacl_server(argc, argv);
    }
    if (wcscmp(argv[2], L"impersonation_server") == 0) {
        return child_impersonation_server(argc, argv);
    }
    if (wcscmp(argv[2], L"multi_server") == 0) {
        return child_multi_server(argc, argv);
    }
    if (wcscmp(argv[2], L"message_server") == 0) {
        return child_message_server(argc, argv);
    }
    ipc_out("test_named_pipe: unknown child role %ls\n", argv[2]);
    return 2;
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                              */
/* ------------------------------------------------------------------------- */

static void spawn_two_children(wchar_t *args1, wchar_t *args2,
                              ipc_child_process *c1, ipc_child_process *c2,
                              DWORD *err)
{
    ZeroMemory(c1, sizeof(*c1));
    ZeroMemory(c2, sizeof(*c2));
    if (!ipc_child_spawn(NULL, args1, NULL, 0, c1, err) ||
        !ipc_child_spawn(NULL, args2, NULL, 0, c2, err)) {
        ipc_child_close(c1);
        ipc_child_close(c2);
        ZeroMemory(c1, sizeof(*c1));
        ZeroMemory(c2, sizeof(*c2));
    }
}

static void byte_mode_cross_process(void)
{
    wchar_t base[64];
    wchar_t name[256];
    wchar_t server_args[320];
    wchar_t client_args[320];
    ipc_child_process server;
    ipc_child_process client;
    DWORD err = 0;
    DWORD code = 0;

    ZeroMemory(&server, sizeof(server));
    ZeroMemory(&client, sizeof(client));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabPipeByte");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);
    swprintf(server_args, IPC_ARRAYSIZE(server_args), L"--child server %ls byte 5", name);
    swprintf(client_args, IPC_ARRAYSIZE(client_args), L"--child client %ls 5", name);

    spawn_two_children(server_args, client_args, &server, &client, &err);
    if (!IPC_ASSERT_MSG(server.process != NULL && client.process != NULL,
                        "spawn server/client failed: err=%lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client, 15000, &code, &err),
                        "client did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "byte-mode client failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "byte-mode server failed: exit=%lu", (unsigned long)code);

cleanup:
    ipc_child_close(&server);
    ipc_child_close(&client);
}

static void message_mode_boundaries(void)
{
    wchar_t base[64];
    wchar_t name[256];
    wchar_t server_args[320];
    wchar_t client_args[320];
    ipc_child_process server;
    ipc_child_process client;
    DWORD err = 0;
    DWORD code = 0;

    ZeroMemory(&server, sizeof(server));
    ZeroMemory(&client, sizeof(client));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabPipeMsg");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);
    swprintf(server_args, IPC_ARRAYSIZE(server_args), L"--child message_server %ls", name);
    swprintf(client_args, IPC_ARRAYSIZE(client_args), L"--child client %ls 5 big", name);

    spawn_two_children(server_args, client_args, &server, &client, &err);
    if (!IPC_ASSERT_MSG(server.process != NULL && client.process != NULL,
                        "spawn message server/client failed: err=%lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client, 15000, &code, &err),
                        "message client did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "message client failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "message server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0,
                   "message server failed: exit=%lu (12/18=prefix read, 13=bad length, "
                   "14/22=payload read, 15=size, 16=content, 19=whole re-read, "
                   "20=echo write, 21=MORE_DATA missing, 23=marker, 24=wait EOF, "
                   "25=disconnect, 26=no MORE_DATA case)",
                   (unsigned long)code);

cleanup:
    ipc_child_close(&server);
    ipc_child_close(&client);
}

static void multi_instance_serving(void)
{
    wchar_t base[64];
    wchar_t name[256];
    wchar_t server_args[320];
    wchar_t client_args[320];
    ipc_child_process server;
    ipc_child_process client1;
    ipc_child_process client2;
    DWORD err = 0;
    DWORD code = 0;

    ZeroMemory(&server, sizeof(server));
    ZeroMemory(&client1, sizeof(client1));
    ZeroMemory(&client2, sizeof(client2));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabPipeMulti");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);
    swprintf(server_args, IPC_ARRAYSIZE(server_args), L"--child multi_server %ls 0 2",
             name);
    swprintf(client_args, IPC_ARRAYSIZE(client_args), L"--child client %ls 1", name);

    spawn_two_children(server_args, client_args, &server, &client1, &err);
    if (!IPC_ASSERT_MSG(server.process != NULL && client1.process != NULL,
                        "spawn multi server/client1 failed: err=%lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    /* A second client connects while the first connection is served. */
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, client_args, NULL, 0, &client2, &err),
                        "spawn client2 failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client1, 15000, &code, &err),
                        "client1 did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "client1 failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client2, 15000, &code, &err),
                        "client2 did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "client2 failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "multi server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "multi server failed: exit=%lu", (unsigned long)code);

cleanup:
    ipc_child_close(&server);
    ipc_child_close(&client1);
    ipc_child_close(&client2);
}

static void dacl_localization_and_query(void)
{
    wchar_t sid[128];
    wchar_t sddl[256];
    wchar_t base[64];
    wchar_t name[256];
    wchar_t server_args[320];
    wchar_t client_args[320];
    ipc_child_process server;
    ipc_child_process client;
    DWORD err = 0;
    DWORD code = 0;

    ZeroMemory(&server, sizeof(server));
    ZeroMemory(&client, sizeof(client));
    if (!IPC_ASSERT_MSG(ipc_current_user_sid_string(sid, IPC_ARRAYSIZE(sid), &err),
                        "current user SID failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        return;
    }
    if (!IPC_ASSERT_MSG(ipc_current_user_only_sddl(sddl, IPC_ARRAYSIZE(sddl), &err),
                        "build user-only SDDL failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        return;
    }
    ipc_out("dacl pipe: SDDL=%ls\n", sddl);

    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabPipeDacl");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);
    swprintf(server_args, IPC_ARRAYSIZE(server_args), L"--child dacl_server %ls %ls",
             name, sddl);
    swprintf(client_args, IPC_ARRAYSIZE(client_args), L"--child client %ls 1", name);

    spawn_two_children(server_args, client_args, &server, &client, &err);
    if (!IPC_ASSERT_MSG(server.process != NULL && client.process != NULL,
                        "spawn dacl server/client failed: err=%lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client, 15000, &code, &err),
                        "dacl client did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "dacl client failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "dacl server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "dacl server failed: exit=%lu", (unsigned long)code);

cleanup:
    ipc_child_close(&server);
    ipc_child_close(&client);
}

static void impersonation_privilege_probe(void)
{
    wchar_t base[64];
    wchar_t name[256];
    wchar_t server_args[320];
    wchar_t client_args[320];
    ipc_child_process server;
    ipc_child_process client;
    DWORD err = 0;
    DWORD code = 0;
    BOOL elevated;

    ZeroMemory(&server, sizeof(server));
    ZeroMemory(&client, sizeof(client));
    elevated = ipc_is_process_elevated();
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabPipeImpersonate");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);
    swprintf(server_args, IPC_ARRAYSIZE(server_args),
             L"--child impersonation_server %ls", name);
    swprintf(client_args, IPC_ARRAYSIZE(client_args), L"--child client %ls 0", name);

    spawn_two_children(server_args, client_args, &server, &client, &err);
    if (!IPC_ASSERT_MSG(server.process != NULL && client.process != NULL,
                        "spawn impersonation server/client failed: err=%lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&client, 15000, &code, &err),
                        "impersonation client did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "impersonation client failed: exit=%lu", (unsigned long)code);
    if (!IPC_ASSERT_MSG(ipc_child_wait(&server, 15000, &code, &err),
                        "impersonation server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!elevated) {
        IPC_ASSERT_MSG(code == ERROR_PRIVILEGE_NOT_HELD || code == 1368 || code == 1307,
                       "non-elevated ImpersonateNamedPipeClient must fail "
                       "(documented error 1314/1368/1307), server exit=%lu",
                       (unsigned long)code);
    } else {
        IPC_ASSERT_MSG(code == 0,
                       "elevated ImpersonateNamedPipeClient expected success, "
                       "server exit=%lu", (unsigned long)code);
    }

cleanup:
    ipc_child_close(&server);
    ipc_child_close(&client);
}

static const ipc_test_case g_cases[] = {
    {"byte_mode_cross_process", byte_mode_cross_process},
    {"message_mode_boundaries", message_mode_boundaries},
    {"multi_instance_serving", multi_instance_serving},
    {"dacl_localization_and_query", dacl_localization_and_query},
    {"impersonation_privilege_probe", impersonation_privilege_probe},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_named_pipe", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
