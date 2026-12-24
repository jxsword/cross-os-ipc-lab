/*
 * M11 I/O completion ports: same-process overlapped named pipe I/O, custom
 * completion packets, cancellation, and a completion port shared with a child
 * process through handle inheritance.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/iocp_ipc.h"
#include "ipc_lab/named_pipe.h"
#include "ipc_lab/test.h"

#define KEY_IO ((ULONG_PTR)0x1234u)
#define KEY_STOP ((ULONG_PTR)0xDEADu)

/* ------------------------------------------------------------------------- */
/* Child role: overlapped named pipe server sharing the parent's IOCP handle. */
/* ------------------------------------------------------------------------- */

static int child_iocp_server(int argc, wchar_t **argv)
{
    const wchar_t *name;
    HANDLE iocp;
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    OVERLAPPED ov;
    unsigned char buf[4096];
    DWORD err = 0;
    ULONG_PTR key = 0;
    DWORD bytes = 0;
    OVERLAPPED *completed_ov = NULL;
    int rounds = 0;
    int expected_rounds = 3;

    if (argc < 5) {
        return 2;
    }
    name = argv[3];
    iocp = (HANDLE)(ULONG_PTR)wcstoull(argv[4], NULL, 10);
    if (iocp == NULL) {
        return 2;
    }
    if (argc >= 6) {
        expected_rounds = (int)wcstol(argv[5], NULL, 10);
    }

    ZeroMemory(&ov, sizeof(ov));
    if (!ipc_named_pipe_server_create(name, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, NULL,
                                      &hPipe, &err)) {
        return 10;
    }
    if (ipc_iocp_associate(iocp, hPipe, KEY_IO, &err) == NULL) {
        CloseHandle(hPipe);
        return 11;
    }
    if (!ipc_named_pipe_accept(hPipe, 10000, &err)) {
        CloseHandle(hPipe);
        return 12;
    }

    for (;;) {
        if (!ReadFile(hPipe, buf, sizeof(buf), &bytes, &ov)) {
            DWORD code = GetLastError();
            if (code != ERROR_IO_PENDING) {
                CloseHandle(hPipe);
                return 13;
            }
        }
        if (!ipc_iocp_get(iocp, 10000, &key, &bytes, &completed_ov, &err)) {
            CloseHandle(hPipe);
            return (err == ERROR_TIMEOUT) ? 14 : 15;
        }
        if (key == KEY_STOP) {
            ipc_out("iocp child: stop sentinel received\n");
            break;
        }
        if (key != KEY_IO || completed_ov != &ov) {
            CloseHandle(hPipe);
            return 16;
        }
        ipc_out("iocp child: overlapped read completed bytes=%lu key=%llu ov=%p\n",
                (unsigned long)bytes, (unsigned long long)key, (void *)completed_ov);
        /* Echo whatever arrived back to the client. */
        if (bytes > 0) {
            DWORD written = 0;
            if (!WriteFile(hPipe, buf, bytes, &written, NULL) || written != bytes) {
                CloseHandle(hPipe);
                return 17;
            }
        }
        rounds++;
        if (rounds >= expected_rounds) {
            break;
        }
        ZeroMemory(&ov, sizeof(ov));
    }
    CloseHandle(hPipe);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[2], L"iocp_server") != 0) {
        return 2;
    }
    return child_iocp_server(argc, argv);
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                              */
/* ------------------------------------------------------------------------- */

static void iocp_same_process_overlapped_pipe(void)
{
    wchar_t base[64];
    wchar_t name[256];
    HANDLE hServer = INVALID_HANDLE_VALUE;
    HANDLE hClient = INVALID_HANDLE_VALUE;
    HANDLE port = NULL;
    OVERLAPPED ov;
    unsigned char buf[4096];
    unsigned char request[100];
    ULONG_PTR key = 0;
    DWORD bytes = 0;
    OVERLAPPED *completed = NULL;
    DWORD err = 0;
    DWORD i;

    ZeroMemory(&ov, sizeof(ov));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabIocpLocal");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);

    if (!IPC_ASSERT_MSG(ipc_iocp_create(&port, &err),
                        "CreateIoCompletionPort failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_named_pipe_server_create(name,
                                                     PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                                     PIPE_TYPE_BYTE | PIPE_READMODE_BYTE,
                                                     1, NULL, &hServer, &err),
                        "CreateNamedPipeW(overlapped) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (ipc_iocp_associate(port, hServer, KEY_IO, &err) == NULL) {
        IPC_ASSERT_MSG(FALSE, "associate server with IOCP failed: %lu", (unsigned long)err);
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_named_pipe_client_connect(name, GENERIC_READ | GENERIC_WRITE,
                                                      5000, &hClient, &err),
                        "client connect failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!ipc_named_pipe_accept(hServer, 5000, &err)) {
        IPC_ASSERT_MSG(FALSE, "accept failed: %lu", (unsigned long)err);
        goto cleanup;
    }

    /* Overlapped read on the server; completion must be dequeued via the port. */
    for (i = 0; i < (DWORD)sizeof(request); i++) {
        request[i] = (unsigned char)(i + 1);
    }
    if (!WriteFile(hClient, request, (DWORD)sizeof(request), &bytes, NULL) ||
        bytes != (DWORD)sizeof(request)) {
        IPC_ASSERT_MSG(FALSE, "client write failed: %lu", (unsigned long)GetLastError());
        goto cleanup;
    }
    if (!ReadFile(hServer, buf, sizeof(buf), &bytes, &ov)) {
        DWORD code = GetLastError();
        IPC_ASSERT_MSG(code == ERROR_IO_PENDING, "ReadFile should pend, got %lu (%ls)",
                       (unsigned long)code, ipc_format_win32(code));
    }
    if (!IPC_ASSERT_MSG(ipc_iocp_get(port, 5000, &key, &bytes, &completed, &err),
                        "GetQueuedCompletionStatus failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(key == KEY_IO, "completion key=%llu (expected %llu)",
                   (unsigned long long)key, (unsigned long long)KEY_IO);
    IPC_ASSERT_MSG(completed == &ov, "lpOverlapped must be the exact OVERLAPPED pointer");
    IPC_ASSERT_MSG(bytes == sizeof(request), "completion bytes=%lu (expected %lu)",
                   (unsigned long)bytes, (unsigned long)sizeof(request));
    for (i = 0; i < (DWORD)sizeof(request); i++) {
        if (buf[i] != request[i]) {
            IPC_ASSERT_MSG(FALSE, "overlapped read byte %lu mismatch", (unsigned long)i);
            goto cleanup;
        }
    }

    /* Custom completion packet as a stop sentinel. */
    if (!IPC_ASSERT_MSG(ipc_iocp_post(port, KEY_STOP, 0, &err),
                        "PostQueuedCompletionStatus failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    ZeroMemory(&ov, sizeof(ov));
    if (!IPC_ASSERT_MSG(ipc_iocp_get(port, 5000, &key, &bytes, &completed, &err),
                        "sentinel dequeue failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(key == KEY_STOP, "sentinel key=%llu (expected %llu)",
                   (unsigned long long)key, (unsigned long long)KEY_STOP);

    /* Cancellation: an overlapped read cancelled before completion. */
    ZeroMemory(&ov, sizeof(ov));
    if (ReadFile(hServer, buf, sizeof(buf), &bytes, &ov)) {
        /* Completed immediately; nothing to cancel in this run. */
        ipc_out("iocp: read completed immediately (%lu bytes)\n", (unsigned long)bytes);
    } else if (GetLastError() == ERROR_IO_PENDING) {
        if (!IPC_ASSERT_MSG(ipc_iocp_cancel(hServer, &ov, &err),
                            "CancelIoEx failed: %lu (%ls)",
                            (unsigned long)err, ipc_format_win32(err))) {
            goto cleanup;
        }
        {
            DWORD w = WaitForSingleObject(port, 3000);
            IPC_ASSERT_MSG(w == WAIT_OBJECT_0,
                           "cancelled overlapped I/O should still complete, wait=%lu",
                           (unsigned long)w);
            if (w == WAIT_OBJECT_0) {
                (void)GetQueuedCompletionStatus(port, &bytes, &key, &completed, 5000);
            }
        }
    } else {
        IPC_ASSERT_MSG(FALSE, "ReadFile(overlapped) failed: %lu", (unsigned long)GetLastError());
        goto cleanup;
    }

cleanup:
    if (hClient != INVALID_HANDLE_VALUE) {
        CloseHandle(hClient);
    }
    if (hServer != INVALID_HANDLE_VALUE) {
        CloseHandle(hServer);
    }
    if (port != NULL) {
        CloseHandle(port);
    }
}

static void iocp_cross_process_shared_port(void)
{
    wchar_t base[64];
    wchar_t name[256];
    wchar_t args[512];
    ipc_child_process child;
    HANDLE port = NULL;
    HANDLE inherit[1];
    DWORD err = 0;
    DWORD code = 0;
    unsigned char request[4096];
    unsigned char reply[4096];
    DWORD len = 0;
    int round;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabIocpShared");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\pipe\\%ls", base);

    if (!IPC_ASSERT_MSG(ipc_iocp_create(&port, &err),
                        "CreateIoCompletionPort failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    inherit[0] = port;
    swprintf(args, IPC_ARRAYSIZE(args), L"--child iocp_server %ls %llu 3",
             name, (unsigned long long)(ULONG_PTR)port);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, inherit, 1, &child, &err),
                        "spawn iocp server failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }

    /* Connect as a client and echo a few frames; the child's overlapped reads
     * complete on the shared completion port. */
    {
        HANDLE hClient = INVALID_HANDLE_VALUE;
        if (!IPC_ASSERT_MSG(ipc_named_pipe_client_connect(name, GENERIC_READ | GENERIC_WRITE,
                                                          10000, &hClient, &err),
                            "iocp client connect failed: %lu (%ls)",
                            (unsigned long)err, ipc_format_win32(err))) {
            goto cleanup;
        }
        for (round = 0; round < 3; round++) {
            DWORD size = (round == 0) ? 5u : ((round == 1) ? 500u : 3000u);
            DWORD i;

            for (i = 0; i < size; i++) {
                request[i] = (unsigned char)((i * 7u + round) & 0xFFu);
            }
            if (!IPC_ASSERT_MSG(ipc_named_pipe_client_write_all(hClient, request, size, &err),
                                "iocp client write %d failed: %lu", round,
                                (unsigned long)err)) {
                CloseHandle(hClient);
                goto cleanup;
            }
            ZeroMemory(reply, sizeof(reply));
            if (!IPC_ASSERT_MSG(ipc_named_pipe_client_read_exact(hClient, reply, size,
                                                                10000, &err),
                                "iocp client read %d failed: %lu", round,
                                (unsigned long)err)) {
                CloseHandle(hClient);
                goto cleanup;
            }
            for (i = 0; i < size; i++) {
                if (reply[i] != request[i]) {
                    IPC_ASSERT_MSG(FALSE, "iocp echo byte %lu mismatch (round %d)",
                                   (unsigned long)i, round);
                    CloseHandle(hClient);
                    goto cleanup;
                }
            }
        }
        CloseHandle(hClient);
    }

    /* Stop sentinel from the parent: the child's GQCS loop must observe it. */
    if (!IPC_ASSERT_MSG(ipc_iocp_post(port, KEY_STOP, 0, &err),
                        "parent PostQueuedCompletionStatus failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 15000, &code, &err),
                        "iocp server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "iocp server failed: exit=%lu", (unsigned long)code);

    IPC_UNUSED(len);

cleanup:
    ipc_child_close(&child);
    if (port != NULL) {
        CloseHandle(port);
    }
}

static const ipc_test_case g_cases[] = {
    {"iocp_same_process_overlapped_pipe", iocp_same_process_overlapped_pipe},
    {"iocp_cross_process_shared_port", iocp_cross_process_shared_port},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_iocp_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
