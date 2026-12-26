#include "ipc_lab/test.h"

#include <pthread.h>

typedef struct ipc_test_state {
    const char *suite;
    int cases;
    int checks;
    int passes;
    int failures;
    int skips;
    int skip_cases; /* 以 skip 结束的用例数（finish 的 77 判定依据） */
} ipc_test_state;

static ipc_test_state g_test;
static pthread_mutex_t g_test_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_fmt_ring[8][512];
static _Atomic long g_fmt_slot = -1;

static const char *ipc_test_basename(const char *path)
{
    const char *base = strrchr(path, '/');

    return (base != NULL) ? base + 1 : path;
}

void ipc_test_init(const char *suite_name, int argc, char **argv)
{
    IPC_UNUSED(argc);
    IPC_UNUSED(argv);
    memset(&g_test, 0, sizeof(g_test));
    g_test.suite = (suite_name != NULL) ? suite_name : "test";
    ipc_out("==== %s ====\n", g_test.suite);
}

const char *ipc_test_suite(void)
{
    return (g_test.suite != NULL) ? g_test.suite : "test";
}

const char *ipc_test_format(const char *fmt, ...)
{
    long slot = atomic_fetch_add(&g_fmt_slot, 1) + 1;
    char *buf = g_fmt_ring[(size_t)slot % IPC_ARRAYSIZE(g_fmt_ring)];
    va_list ap;

    va_start(ap, fmt);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral" /* 本函数即 printf 封装 */
    vsnprintf(buf, 512, (fmt != NULL) ? fmt : "", ap);
#pragma clang diagnostic pop
    va_end(ap);
    buf[511] = '\0';
    return buf;
}

int ipc_test_check(int ok, const char *expr, const char *detail, const char *file, int line)
{
    pthread_mutex_lock(&g_test_lock);
    g_test.checks++;
    if (ok) {
        g_test.passes++;
    } else {
        g_test.failures++;
    }
    pthread_mutex_unlock(&g_test_lock);

    if (!ok) {
        const char *base = ipc_test_basename(file);
        if (detail != NULL && detail[0] != '\0') {
            ipc_out("[FAIL] %s:%d: %s (%s)\n", base, line, expr, detail);
        } else {
            ipc_out("[FAIL] %s:%d: %s\n", base, line, expr);
        }
    }
    return ok;
}

void ipc_test_skip(const char *reason, const char *file, int line)
{
    pthread_mutex_lock(&g_test_lock);
    g_test.skips++;
    pthread_mutex_unlock(&g_test_lock);
    ipc_out("[SKIP] %s:%d: %s\n", ipc_test_basename(file), line,
            (reason != NULL) ? reason : "skipped");
}

void ipc_test_skip_global(const char *reason)
{
    pthread_mutex_lock(&g_test_lock);
    g_test.skips++;
    pthread_mutex_unlock(&g_test_lock);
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
        } else if (g_test.skips > skip_before) {
            /* 本用例内发生过 skip（含先做了部分检查后 skip）：计为 skip 用例。
             * CI 实证教训：仅按 passes==0 判定会漏掉「先检查后 skip」的用例，
             * 使全 skip 套件误报 Passed（test_xpc_service 教训）。 */
            g_test.skip_cases++;
            ipc_out("[SKIP] %s\n", (cases[i].name != NULL) ? cases[i].name : "(unnamed)");
        } else {
            ipc_out("[PASS] %s\n", (cases[i].name != NULL) ? cases[i].name : "(unnamed)");
        }
    }
    return g_test.failures;
}

int ipc_test_finish(void)
{
    ipc_out("[SUMMARY] %s: cases=%d checks=%d passed=%d failed=%d skipped=%d skip_cases=%d\n",
            ipc_test_suite(), g_test.cases, g_test.checks, g_test.passes,
            g_test.failures, g_test.skips, g_test.skip_cases);
    if (g_test.failures > 0) {
        return 1;
    }
    /* 全部用例均 skip（或无用例但有全局 skip）→ 77；混合套件仍返回 0（部分实跑） */
    if (g_test.skips > 0 && (g_test.cases == 0 || g_test.skip_cases == g_test.cases)) {
        return 77; /* CTest SKIP_RETURN_CODE */
    }
    return 0;
}
