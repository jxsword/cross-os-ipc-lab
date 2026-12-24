#ifndef IPC_LAB_HARNESS_H
#define IPC_LAB_HARNESS_H

#include <sys/types.h>

/* Spawn "/proc/self/exe --child <role> [extra_args...]".
 * Only inherit_fd (if >= 0) has FD_CLOEXEC cleared. */
pid_t ipc_harness_spawn(const char *role, const char *const *extra_args,
                        int inherit_fd, int timeout_ms);

/* Bounded monotonic-clock wait; returns child exit status (0..255), or -1 on timeout. */
int ipc_harness_wait(pid_t pid, int timeout_ms);

void ipc_harness_kill_group(pid_t pid);

/* Async-signal-safe helper for child path right after fork. */
void ipc_harness_child_check_parent(pid_t expected_parent);

#endif
