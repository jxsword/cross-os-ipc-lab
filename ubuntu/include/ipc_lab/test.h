#ifndef IPC_LAB_TEST_H
#define IPC_LAB_TEST_H

#include <errno.h>

typedef struct {
    const char *name;
    int total;
    int passed;
    int failed;
    int skipped;
} ipc_test_state;

extern ipc_test_state ipc_test_state_g;
extern int ipc_test_cumulative_failed;

void ipc_test_begin(const char *name);
int ipc_test_end(void);
void ipc_test_assert(int ok, const char *expr, const char *file, int line);
void ipc_test_assert_msg(int ok, const char *expr, const char *file, int line,
                         const char *fmt, ...);
void ipc_test_assert_errno(int err, int expected, const char *expr,
                           const char *file, int line);
void ipc_test_skip(const char *file, int line, const char *fmt, ...);
void ipc_test_note(const char *fmt, ...);

#define IPC_ASSERT(expr) \
    ipc_test_assert(!!(expr), #expr, __FILE__, __LINE__)

#define IPC_ASSERT_MSG(expr, ...) \
    ipc_test_assert_msg(!!(expr), #expr, __FILE__, __LINE__, __VA_ARGS__)

#define IPC_ASSERT_ERRNO(expr, expected) do { \
    (void)(expr); \
    int ipc_saved_errno_ = errno; \
    ipc_test_assert_errno(ipc_saved_errno_, (expected), #expr, __FILE__, __LINE__); \
} while (0)

#define IPC_SKIP(...) do { \
    ipc_test_skip(__FILE__, __LINE__, __VA_ARGS__); \
    goto cleanup; \
} while (0)

#define IPC_TEST_RUN(fn) do { (fn)(); } while (0)

#endif
