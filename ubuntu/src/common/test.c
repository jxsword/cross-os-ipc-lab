#include "ipc_lab/test.h"
#include "ipc_lab/error.h"

#include <stdarg.h>
#include <stdio.h>

ipc_test_state ipc_test_state_g = { "uninitialized", 0, 0, 0, 0 };
int ipc_test_cumulative_failed = 0;

void ipc_test_begin(const char *name)
{
    ipc_test_state_g.name = name;
    ipc_test_state_g.total = 0;
    ipc_test_state_g.passed = 0;
    ipc_test_state_g.failed = 0;
    ipc_test_state_g.skipped = 0;
}

static void ipc_test_count(void)
{
    ipc_test_state_g.total++;
}

void ipc_test_assert(int ok, const char *expr, const char *file, int line)
{
    ipc_test_count();
    if (ok) {
        ipc_test_state_g.passed++;
        printf("[PASS] %s:%d %s\n", file, line, expr);
    } else {
        ipc_test_state_g.failed++;
        ipc_test_cumulative_failed++;
        fprintf(stderr, "[FAIL] %s:%d %s (errno=%s)\n",
                file, line, expr, ipc_last_error_string());
    }
    fflush(stdout);
    fflush(stderr);
}

void ipc_test_assert_msg(int ok, const char *expr, const char *file, int line,
                         const char *fmt, ...)
{
    ipc_test_count();
    if (ok) {
        ipc_test_state_g.passed++;
        printf("[PASS] %s:%d %s\n", file, line, expr);
    } else {
        ipc_test_state_g.failed++;
        ipc_test_cumulative_failed++;
        va_list ap;
        fprintf(stderr, "[FAIL] %s:%d %s: ", file, line, expr);
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
        fputc('\n', stderr);
    }
    fflush(stdout);
    fflush(stderr);
}

void ipc_test_assert_errno(int err, int expected, const char *expr,
                           const char *file, int line)
{
    ipc_test_count();
    if (err == expected) {
        ipc_test_state_g.passed++;
        printf("[PASS] %s:%d %s -> errno=%s\n", file, line, expr,
               ipc_format_errno(err));
    } else {
        ipc_test_state_g.failed++;
        ipc_test_cumulative_failed++;
        fprintf(stderr, "[FAIL] %s:%d %s: expected errno=%s, got %s\n",
                file, line, expr, ipc_format_errno(expected),
                ipc_format_errno(err));
    }
    fflush(stdout);
    fflush(stderr);
}

void ipc_test_skip(const char *file, int line, const char *fmt, ...)
{
    ipc_test_count();
    ipc_test_state_g.skipped++;
    va_list ap;
    printf("[SKIP] %s:%d ", file, line);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fputc('\n', stdout);
    fflush(stdout);
}

void ipc_test_note(const char *fmt, ...)
{
    va_list ap;
    printf("[NOTE] ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fputc('\n', stdout);
    fflush(stdout);
}

int ipc_test_end(void)
{
    printf("[SUM ] %s: total=%d pass=%d fail=%d skip=%d\n",
           ipc_test_state_g.name, ipc_test_state_g.total,
           ipc_test_state_g.passed, ipc_test_state_g.failed,
           ipc_test_state_g.skipped);
    fflush(stdout);
    if (ipc_test_cumulative_failed > 0) {
        return 1;
    }
    if (ipc_test_state_g.passed == 0 && ipc_test_state_g.skipped > 0) {
        return 77;
    }
    return 0;
}
