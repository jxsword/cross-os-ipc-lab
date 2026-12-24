#include "ipc_lab/test.h"
#include "ipc_lab/error.h"

typedef struct ipc_test_state {
    const char *suite;
    int cases;
    int checks;
    int passes;
    int failures;
    int skips;
} ipc_test_state;

static ipc_test_state g_test;
static SRWLOCK g_test_lock = SRWLOCK_INIT;
static char g_fmt_ring[8][512];
static volatile LONG g_fmt_slot = -1;

void ipc_test_init(const char *suite_name, int argc, wchar_t **argv)
{
    IPC_UNUSED(argc);
    IPC_UNUSED(argv);
    ZeroMemory(&g_test, sizeof(g_test));
    g_test.suite = (suite_name != NULL) ? suite_name : "test";
    ipc_out("==== %s ====\n", g_test.suite);
}

const char *ipc_test_suite(void)
{
    return (g_test.suite != NULL) ? g_test.suite : "test";
}

const char *ipc_test_format(const char *fmt, ...)
{
    LONG slot = InterlockedIncrement(&g_fmt_slot);
    char *buf = g_fmt_ring[(ULONG)slot % IPC_ARRAYSIZE(g_fmt_ring)];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, 512, (fmt != NULL) ? fmt : "", ap);
    va_end(ap);
    buf[511] = '\0';
    return buf;
}

int ipc_test_check(int ok, const char *expr, const char *detail, const char *file, int line)
{
    AcquireSRWLockExclusive(&g_test_lock);
    g_test.checks++;
    if (ok) {
        g_test.passes++;
    } else {
        g_test.failures++;
    }
    ReleaseSRWLockExclusive(&g_test_lock);

    if (!ok) {
        const char *base = strrchr(file, '\\');
        if (base == NULL) {
            base = strrchr(file, '/');
        }
        base = (base != NULL) ? base + 1 : file;
        if (detail != NULL && detail[0] != '\0') {
            ipc_out("[FAIL] %s:%d: %s (%s)\n", base, line, expr, detail);
        } else {
            ipc_out("[FAIL] %s:%d: %s\n", base, line, expr);
        }
    }
    return ok;
}

int ipc_test_check_win32_eval(int ok, const char *expr, const char *file, int line)
{
    DWORD err = ok ? 0 : GetLastError();
    char detail[256];
    if (ok) {
        detail[0] = '\0';
    } else {
        wchar_t wdetail[256];
        wchar_t *wtext = wcsncpy_s(wdetail, IPC_ARRAYSIZE(wdetail), ipc_format_win32(err), _TRUNCATE) == 0
                             ? wdetail
                             : wdetail;
        char msg[256];
        ipc_utf16_to_utf8(wtext, msg, sizeof(msg));
        snprintf(detail, sizeof(detail), "Win32 error %lu: %s", (unsigned long)err, msg);
    }
    return ipc_test_check(ok, expr, detail, file, line);
}

void ipc_test_skip(const char *reason, const char *file, int line)
{
    const char *base = strrchr(file, '\\');
    if (base == NULL) {
        base = strrchr(file, '/');
    }
    base = (base != NULL) ? base + 1 : file;
    AcquireSRWLockExclusive(&g_test_lock);
    g_test.skips++;
    ReleaseSRWLockExclusive(&g_test_lock);
    ipc_out("[SKIP] %s:%d: %s\n", base, line, (reason != NULL) ? reason : "skipped");
}

void ipc_test_skip_global(const char *reason)
{
    AcquireSRWLockExclusive(&g_test_lock);
    g_test.skips++;
    ReleaseSRWLockExclusive(&g_test_lock);
    ipc_out("[SKIP] %s: %s\n", ipc_test_suite(), (reason != NULL) ? reason : "skipped");
}

int ipc_test_failed(void)
{
    return g_test.failures > 0;
}

int ipc_test_skipped(void)
{
    return g_test.skips > 0;
}

int ipc_test_run_cases(const ipc_test_case *cases, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        int fail_before = g_test.failures;
        int check_before = g_test.checks;
        int skip_before = g_test.skips;

        if (cases[i].name != NULL) {
            ipc_out("[CASE] %s\n", cases[i].name);
        }
        if (cases[i].fn != NULL) {
            cases[i].fn();
        }
        g_test.cases++;
        if (g_test.failures > fail_before) {
            ipc_out("[FAIL] %s\n", (cases[i].name != NULL) ? cases[i].name : "(unnamed)");
        } else if (g_test.checks == check_before && g_test.skips > skip_before) {
            ipc_out("[SKIP] %s\n", (cases[i].name != NULL) ? cases[i].name : "(unnamed)");
        } else {
            ipc_out("[PASS] %s\n", (cases[i].name != NULL) ? cases[i].name : "(unnamed)");
        }
    }
    return g_test.failures;
}

int ipc_test_finish(void)
{
    ipc_out("[SUMMARY] %s: cases=%d checks=%d passed=%d failed=%d skipped=%d\n",
            ipc_test_suite(), g_test.cases, g_test.checks, g_test.passes,
            g_test.failures, g_test.skips);
    if (g_test.failures > 0) {
        return 1;
    }
    if (g_test.passes == 0 && g_test.skips > 0) {
        return 77; /* CTest SKIP_RETURN_CODE */
    }
    return 0;
}
