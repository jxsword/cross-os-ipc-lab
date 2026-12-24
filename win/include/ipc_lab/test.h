#ifndef IPC_LAB_TEST_H
#define IPC_LAB_TEST_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

typedef void (*ipc_test_fn)(void);

typedef struct ipc_test_case {
    const char *name;
    ipc_test_fn fn;
} ipc_test_case;

/* Framework lifecycle. */
void ipc_test_init(const char *suite_name, int argc, wchar_t **argv);
int ipc_test_finish(void);
int ipc_test_run_cases(const ipc_test_case *cases, size_t count);

/* Assertion / skip primitives (usually used through the macros below). */
int ipc_test_check(int ok, const char *expr, const char *detail, const char *file, int line);
int ipc_test_check_win32_eval(int ok, const char *expr, const char *file, int line);
void ipc_test_skip(const char *reason, const char *file, int line);
void ipc_test_skip_global(const char *reason);
const char *ipc_test_format(const char *fmt, ...);

int ipc_test_failed(void);
int ipc_test_skipped(void);
const char *ipc_test_suite(void);

/* Assertions return non-zero on success so callers may use `if (!IPC_ASSERT(...)) goto cleanup;`. */
#define IPC_ASSERT(cond) \
    ipc_test_check(!!(cond), #cond, NULL, __FILE__, __LINE__)

#define IPC_ASSERT_MSG(cond, ...) \
    ipc_test_check(!!(cond), #cond, ipc_test_format(__VA_ARGS__), __FILE__, __LINE__)

/* Evaluates cond once and captures GetLastError() inside the callee if it is false. */
#define IPC_ASSERT_WIN32(cond) \
    ipc_test_check_win32_eval(!!(cond), #cond, __FILE__, __LINE__)

#define IPC_SKIP(reason) \
    do { ipc_test_skip((reason), __FILE__, __LINE__); return; } while (0)

#define IPC_SKIP_FMT(fmt, ...) \
    do { ipc_test_skip(ipc_test_format(fmt, __VA_ARGS__), __FILE__, __LINE__); return; } while (0)

#define IPC_CASE(name) \
    ipc_test_case { (name), NULL } /* not used directly; kept for documentation */

#endif /* IPC_LAB_TEST_H */
