#ifndef IPC_LAB_EPOLL_EVENTS_H
#define IPC_LAB_EPOLL_EVENTS_H

#include <stdint.h>
#include <sys/epoll.h>

int ipc_epoll_create(int flags);
int ipc_epoll_add(int ep, int fd, uint32_t events, uint64_t data);
int ipc_epoll_mod(int ep, int fd, uint32_t events, uint64_t data);
int ipc_epoll_wait(int ep, struct epoll_event *out, int maxevents, int timeout_ms);

#endif
