/*
 * M04 anonymous pipes: parent spawns a child with redirected stdio through an
 * explicit handle list, then exchanges length-prefixed frames (small and
 * 256 KiB) over two anonymous pipes.
 */
#include "ipc_lab/anonymous_pipe.h"
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/handle_passing.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child role: stdio echo server with length-prefixed framing.                */
/* ------------------------------------------------------------------------- */

static int child_echo(int argc, wchar_t **argv)
{
    unsigned char lenbuf[4];
    unsigned char *buf = NULL;
    DWORD len = 0;
    DWORD total = 0;
    int rounds = 3;
    int round;

    IPC_UNUSED(argc);
    if (argc >= 4) {
        rounds = (int)wcstol(argv[3], NULL, 10);
    }
    buf = (unsigned char *)HeapAlloc(GetProcessHeap(), 0, 256u * 1024u);
    if (buf == NULL) {
        return 20;
    }

    for (round = 0; round < rounds; round++) {
        DWORD got = 0;
        DWORD off = 0;

        /* Read a 4-byte little-endian length, then that many bytes. */
        while (off < sizeof(lenbuf)) {
            DWORD n = 0;
            DWORD w = WaitForSingleObject(GetStdHandle(STD_INPUT_HANDLE), 5000);
            if (w != WAIT_OBJECT_0) {
                HeapFree(GetProcessHeap(), 0, buf);
                return (w == WAIT_TIMEOUT) ? 21 : 22;
            }
            if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), lenbuf + off,
                          (DWORD)sizeof(lenbuf) - off, &n, NULL) || n == 0) {
                HeapFree(GetProcessHeap(), 0, buf);
                return 23;
            }
            off += n;
        }
        len = (DWORD)lenbuf[0] | ((DWORD)lenbuf[1] << 8) | ((DWORD)lenbuf[2] << 16) |
              ((DWORD)lenbuf[3] << 24);
        if (len == 0 || len > 256u * 1024u) {
            HeapFree(GetProcessHeap(), 0, buf);
            return 24;
        }
        off = 0;
        while (off < len) {
            DWORD n = 0;
            DWORD w = WaitForSingleObject(GetStdHandle(STD_INPUT_HANDLE), 5000);
            if (w != WAIT_OBJECT_0) {
                HeapFree(GetProcessHeap(), 0, buf);
                return (w == WAIT_TIMEOUT) ? 25 : 26;
            }
            if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), buf + off, len - off, &n, NULL) ||
                n == 0) {
                HeapFree(GetProcessHeap(), 0, buf);
                return 27;
            }
            off += n;
        }
        /* Echo the payload back with the same framing. */
        if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), lenbuf, (DWORD)sizeof(lenbuf),
                       &got, NULL) || got != (DWORD)sizeof(lenbuf)) {
            HeapFree(GetProcessHeap(), 0, buf);
            return 28;
        }
        if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buf, len, &got, NULL) || got != len) {
            HeapFree(GetProcessHeap(), 0, buf);
            return 29;
        }
        FlushFileBuffers(GetStdHandle(STD_OUTPUT_HANDLE));
        total += len;
    }
    HeapFree(GetProcessHeap(), 0, buf);
    ipc_out("child: echoed %lu bytes in %d rounds\n", (unsigned long)total, rounds);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[2], L"echo") != 0) {
        return 2;
    }
    return child_echo(argc, argv);
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                               */
/* ------------------------------------------------------------------------- */

static BOOL write_frame(HANDLE out, const unsigned char *payload, DWORD len, DWORD *err)
{
    unsigned char lenbuf[4];

    lenbuf[0] = (unsigned char)(len & 0xFF);
    lenbuf[1] = (unsigned char)((len >> 8) & 0xFF);
    lenbuf[2] = (unsigned char)((len >> 16) & 0xFF);
    lenbuf[3] = (unsigned char)((len >> 24) & 0xFF);
    if (!ipc_write_all(out, lenbuf, sizeof(lenbuf), err)) {
        return FALSE;
    }
    return ipc_write_all(out, payload, len, err);
}

static BOOL read_frame(HANDLE in, unsigned char *payload, DWORD max_len, DWORD *len_out,
                       DWORD timeout_ms, DWORD *err)
{
    unsigned char lenbuf[4];
    DWORD len;

    if (!ipc_read_exact(in, lenbuf, sizeof(lenbuf), timeout_ms, err)) {
        return FALSE;
    }
    len = (DWORD)lenbuf[0] | ((DWORD)lenbuf[1] << 8) | ((DWORD)lenbuf[2] << 16) |
          ((DWORD)lenbuf[3] << 24);
    if (len == 0 || len > max_len) {
        *err = ERROR_INVALID_DATA;
        return FALSE;
    }
    if (!ipc_read_exact(in, payload, len, timeout_ms, err)) {
        return FALSE;
    }
    *len_out = len;
    return TRUE;
}

static void anonymous_pipe_stdio_echo(void)
{
    SECURITY_ATTRIBUTES sa;
    /* Pipe A: parent writes -> child stdin. */
    HANDLE hChildInRead = NULL;
    HANDLE hChildInWrite = NULL;
    /* Pipe B: child stdout -> parent reads. */
    HANDLE hChildOutRead = NULL;
    HANDLE hChildOutWrite = NULL;
    ipc_child_process child;
    wchar_t args[64];
    DWORD err = 0;
    DWORD code = 0;
    unsigned char payload[256 * 1024];
    unsigned char got[256 * 1024];
    DWORD len = 0;
    DWORD i;
    DWORD total = 0;
    int round;

    ZeroMemory(&child, sizeof(child));
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = (DWORD)sizeof(sa);
    sa.bInheritHandle = TRUE;

    if (!IPC_ASSERT_MSG(ipc_pipe_create(&sa, &hChildInRead, &hChildInWrite, &err),
                        "CreatePipe(parent->child) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_pipe_create(&sa, &hChildOutRead, &hChildOutWrite, &err),
                        "CreatePipe(child->parent) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    /* Only the child-side ends are inherited (through the explicit handle list). */
    if (!IPC_ASSERT_MSG(ipc_handle_set_inheritable(hChildInWrite, FALSE, &err) &&
                            ipc_handle_set_inheritable(hChildOutRead, FALSE, &err),
                        "clearing inherit on parent-side pipe ends failed: %lu",
                        (unsigned long)err)) {
        goto cleanup;
    }
    swprintf(args, IPC_ARRAYSIZE(args), L"--child echo 3");
    if (!IPC_ASSERT_MSG(ipc_child_spawn_stdio(NULL, args, hChildInRead, hChildOutWrite,
                                              NULL, &child, &err),
                        "spawn echo child failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }

    for (round = 0; round < 3; round++) {
        DWORD size = (round == 0) ? 7u : ((round == 1) ? 1000u : 256u * 1024u);

        for (i = 0; i < size; i++) {
            payload[i] = (unsigned char)((i * 31u + round) & 0xFFu);
        }
        if (!IPC_ASSERT_MSG(write_frame(hChildInWrite, payload, size, &err),
                            "write frame %d failed: %lu", round, (unsigned long)err)) {
            goto cleanup;
        }
        ZeroMemory(got, sizeof(got));
        if (!IPC_ASSERT_MSG(read_frame(hChildOutRead, got, sizeof(got), &len, 10000, &err),
                            "read frame %d failed: %lu", round, (unsigned long)err)) {
            goto cleanup;
        }
        if (!IPC_ASSERT_MSG(len == size, "frame %d length=%lu (expected %lu)",
                            round, (unsigned long)len, (unsigned long)size)) {
            goto cleanup;
        }
        for (i = 0; i < size; i++) {
            if (got[i] != payload[i]) {
                IPC_ASSERT_MSG(FALSE, "frame %d byte %lu mismatch: got 0x%02X expected 0x%02X",
                               round, (unsigned long)i, (unsigned)got[i], (unsigned)payload[i]);
                goto cleanup;
            }
        }
        total += size;
    }
    ipc_out("anonymous pipe: echoed %lu bytes (7/1000/262144) through redirected stdio\n",
            (unsigned long)total);

    /* Close the write end so the child sees EOF and exits. */
    IPC_ASSERT(CloseHandle(hChildInWrite) != FALSE);
    hChildInWrite = NULL;
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 10000, &code, &err),
                        "echo child did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "echo child failed: exit=%lu", (unsigned long)code);

cleanup:
    if (hChildInWrite != NULL) {
        CloseHandle(hChildInWrite);
    }
    if (hChildOutWrite != NULL) {
        CloseHandle(hChildOutWrite);
    }
    if (hChildOutRead != NULL) {
        CloseHandle(hChildOutRead);
    }
    if (hChildInRead != NULL) {
        CloseHandle(hChildInRead);
    }
    ipc_child_close(&child);
}

static const ipc_test_case g_cases[] = {
    {"anonymous_pipe_stdio_echo", anonymous_pipe_stdio_echo},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_anonymous_pipe", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
