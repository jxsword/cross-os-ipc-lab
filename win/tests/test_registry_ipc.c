/*
 * M12 registry exchange across two processes: HKCU sandbox writes +
 * RegNotifyChangeKeyValue wake-ups. Serial: HKCU writes.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/registry_ipc.h"
#include "ipc_lab/test.h"

/* ------------------------------------------------------------------------- */
/* Child role: reader that waits for a registry change.                      */
/* ------------------------------------------------------------------------- */

static int child_registry_reader(int argc, wchar_t **argv)
{
    DWORD err = 0;

    if (argc < 4) {
        return 2;
    }
    if (!ipc_reg_wait_change(argv[3], 10000, &err)) {
        return (err == ERROR_TIMEOUT) ? 20 : 21;
    }
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[2], L"reg_reader") != 0) {
        return 2;
    }
    return child_registry_reader(argc, argv);
}

/* ------------------------------------------------------------------------- */
/* Parent case                                                                */
/* ------------------------------------------------------------------------- */

static void registry_change_exchange(void)
{
    wchar_t key[256];
    wchar_t args[320];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    DWORD value = 0;
    int round;

    ZeroMemory(&child, sizeof(child));
    key[0] = L'\0';
    if (!IPC_ASSERT_MSG(ipc_reg_make_sandbox(key, IPC_ARRAYSIZE(key), &err),
                        "make sandbox failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    /* Seed an initial value so the reader's first wake is race-free. */
    if (!IPC_ASSERT_MSG(ipc_reg_set_dword(key, 0, &err),
                        "seed value failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    swprintf(args, IPC_ARRAYSIZE(args), L"--child reg_reader %ls", key);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn reg reader failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    Sleep(400); /* let the reader register RegNotifyChangeKeyValue */
    /* The reader blocks on RegNotifyChangeKeyValue; write new values. */
    for (round = 1; round <= 3; round++) {
        if (!IPC_ASSERT_MSG(ipc_reg_set_dword(key, (DWORD)round * 111, &err),
                            "set value %d failed: %lu", round,
                            (unsigned long)err)) {
            goto cleanup;
        }
        if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 10000, &code, &err),
                            "reader did not wake for round %d: err=%lu",
                            round, (unsigned long)err)) {
            goto cleanup;
        }
        IPC_ASSERT_MSG(code == 0, "reader failed round %d: exit=%lu", round,
                       (unsigned long)code);
        /* Re-arm for the next round. */
        if (round < 3) {
            if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child,
                                                &err),
                                "re-spawn reader failed: %lu",
                                (unsigned long)err)) {
                goto cleanup;
            }
            Sleep(400); /* let the re-armed reader register */
        }
    }
    /* Final read-back of the last value. */
    if (!IPC_ASSERT_MSG(ipc_reg_get_dword(key, &value, &err),
                        "get value failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(value == 3 * 111, "final value=%lu (expected %lu)",
                   (unsigned long)value, (unsigned long)(3 * 111));

cleanup:
    ipc_child_close(&child);
    if (key[0] != L'\0') {
        IPC_ASSERT(ipc_reg_delete_sandbox(key, &err) == TRUE);
    }
}

static const ipc_test_case g_cases[] = {
    {"registry_change_exchange", registry_change_exchange},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_registry_ipc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}
