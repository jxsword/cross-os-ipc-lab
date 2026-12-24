/*
 * M05 local mailslots: message boundaries, queue/size limits, read timeout
 * and handle lifecycle across two processes.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/mailslot.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child role: mailslot server.                                               */
/* ------------------------------------------------------------------------- */

static int child_server(int argc, wchar_t **argv)
{
    const wchar_t *name;
    HANDLE hSlot;
    DWORD err = 0;
    DWORD round;
    DWORD total = 0;
    unsigned char buf[8192];

    if (argc < 4) {
        return 2;
    }
    name = argv[3];
    hSlot = INVALID_HANDLE_VALUE;
    if (!ipc_mailslot_create_server(name, 4096, 500, &hSlot, &err)) {
        return 10;
    }
    for (round = 0; round < 5; round++) {
        DWORD bytes_read = 0;
        DWORD want = (round == 4) ? 4000u : ((round % 2 == 0) ? 11u : 2048u);
        DWORD i;

        if (!ipc_mailslot_server_read(hSlot, buf, (DWORD)sizeof(buf), 10000,
                                      &bytes_read, &err)) {
            CloseHandle(hSlot);
            return (err == ERROR_IO_PENDING) ? 11 : 12;
        }
        if (bytes_read != want) {
            ipc_out("mailslot server: round %lu got %lu bytes (expected %lu)\n",
                    (unsigned long)round, (unsigned long)bytes_read, (unsigned long)want);
            CloseHandle(hSlot);
            return 13;
        }
        for (i = 0; i < want; i++) {
            if (buf[i] != (unsigned char)((i * 13u + round) & 0xFFu)) {
                CloseHandle(hSlot);
                return 14;
            }
        }
        total += bytes_read;
    }
    ipc_out("mailslot server: received %lu bytes in 5 messages\n", (unsigned long)total);
    CloseHandle(hSlot);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[2], L"server") != 0) {
        return 2;
    }
    return child_server(argc, argv);
}

/* ------------------------------------------------------------------------- */
/* Parent cases                                                              */
/* ------------------------------------------------------------------------- */

static void mailslot_cross_process_messages(void)
{
    wchar_t base[64];
    wchar_t name[256];
    wchar_t args[320];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    int round;

    ZeroMemory(&child, sizeof(child));
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabSlot");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\mailslot\\%ls", base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child server %ls", name);

    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn mailslot server failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    Sleep(200); /* let the server create the slot first */
    for (round = 0; round < 5; round++) {
        DWORD len = (round == 4) ? 4000u : ((round % 2 == 0) ? 11u : 2048u);
        unsigned char msg[4096];
        DWORD i;

        for (i = 0; i < len; i++) {
            msg[i] = (unsigned char)((i * 13u + round) & 0xFFu);
        }
        if (!ipc_mailslot_client_write(base, msg, len, 5000, &err)) {
            ipc_out("mailslot: write message %d failed err=%lu (%ls)\n",
                    round, (unsigned long)err, ipc_format_win32(err));
            IPC_ASSERT_MSG(FALSE, "write message %d failed", round);
            goto cleanup;
        }
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 15000, &code, &err),
                        "mailslot server did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0,
                   "mailslot server failed: exit=%lu (11=read timeout, 12=read error, "
                   "13=size mismatch, 14=content mismatch)", (unsigned long)code);

cleanup:
    ipc_child_close(&child);
}

static void mailslot_read_timeout_and_size_limit(void)
{
    wchar_t base[64];
    wchar_t name[256];
    HANDLE hSlot;
    DWORD err = 0;
    DWORD next = 0;
    DWORD count = 0;
    DWORD maxi = 0;
    DWORD tmo = 0;
    unsigned char buf[64];
    DWORD got = 0;
    unsigned char big[5000];
    int i;

    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabSlotProbe");
    swprintf(name, IPC_ARRAYSIZE(name), L"\\\\.\\mailslot\\%ls", base);

    /* No writer: a read must time out after the slot's read timeout. */
    hSlot = INVALID_HANDLE_VALUE;
    if (!IPC_ASSERT_MSG(ipc_mailslot_create_server(name, 4096, 300, &hSlot, &err),
                        "CreateMailslotW(probe) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        return;
    }
    if (!IPC_ASSERT_MSG(ipc_mailslot_get_info(hSlot, &count, &next, &maxi, &tmo, &err),
                        "GetMailslotInfoW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(count == 0, "empty slot message count=%lu", (unsigned long)count);
    IPC_ASSERT_MSG(next == MAILSLOT_NO_MESSAGE, "empty slot next size=%lu", (unsigned long)next);
    IPC_ASSERT_MSG(maxi == 4096, "slot max size=%lu (expected 4096)", (unsigned long)maxi);
    IPC_ASSERT_MSG(tmo == 300, "slot read timeout=%lu (expected 300)", (unsigned long)tmo);

    ZeroMemory(buf, sizeof(buf));
    if (!ReadFile(hSlot, buf, sizeof(buf), &got, NULL)) {
        DWORD code = GetLastError();
        ipc_out("mailslot: read on empty slot failed err=%lu (%ls)\n",
                (unsigned long)code, ipc_format_win32(code));
        IPC_ASSERT_MSG(code == ERROR_SEM_TIMEOUT,
                       "empty slot read should fail with ERROR_SEM_TIMEOUT(121), got %lu",
                       (unsigned long)code);
    } else {
        IPC_ASSERT_MSG(FALSE, "read on an empty slot should time out");
    }

    /* A message larger than the slot maximum must be rejected by the writer. */
    for (i = 0; i < (int)sizeof(big); i++) {
        big[i] = (unsigned char)i;
    }
    if (ipc_mailslot_client_write(name, big, (DWORD)sizeof(big), 2000, &err)) {
        IPC_ASSERT_MSG(FALSE, "message larger than slot maximum was accepted");
    } else {
        ipc_out("mailslot: oversized message rejected with error=%lu (%ls)\n",
                (unsigned long)err, ipc_format_win32(err));
        IPC_ASSERT(err != ERROR_SUCCESS);
    }

cleanup:
    if (hSlot != INVALID_HANDLE_VALUE) {
        CloseHandle(hSlot);
    }
}

static const ipc_test_case g_cases[] = {
    {"mailslot_cross_process_messages", mailslot_cross_process_messages},
    {"mailslot_read_timeout_and_size_limit", mailslot_read_timeout_and_size_limit},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_mailslot", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
