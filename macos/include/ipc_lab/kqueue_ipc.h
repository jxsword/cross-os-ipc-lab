#ifndef IPC_LAB_KQUEUE_IPC_H
#define IPC_LAB_KQUEUE_IPC_H

/* M09: kqueue 统一事件面（调研档 §6）。 */

#include "ipc_lab/common.h"

#include <sys/event.h>
#include <mach/mach.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

int ipc_kq_create(void);                            /* kqueue() fd */

int ipc_kq_add_fd(int kq, int fd);                  /* EVFILT_READ */
int ipc_kq_add_machport(int kq, mach_port_t recv);  /* EVFILT_MACHPORT */
int ipc_kq_add_proc_exit(int kq, pid_t pid);        /* EVFILT_PROC NOTE_EXIT */
int ipc_kq_add_user(int kq, uint64_t ident);        /* EVFILT_USER（EV_CLEAR） */
int ipc_kq_trigger_user(int kq, uint64_t ident);    /* NOTE_TRIGGER */

/* 等待一个事件：返回 1=有事件，0=超时，-1=错误（errno 置位）。timeout_ms=0 表示无限等。 */
int ipc_kq_wait_event(int kq, struct kevent64_s *out, unsigned timeout_ms);

#endif /* IPC_LAB_KQUEUE_IPC_H */
