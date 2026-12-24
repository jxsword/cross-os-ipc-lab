#ifndef IPC_LAB_FILE_IPC_H
#define IPC_LAB_FILE_IPC_H

#include <stddef.h>
#include <stdint.h>
#include <sys/inotify.h>
#include <sys/types.h>

int ipc_file_publish(const char *dir, const char *name,
                     const void *data, size_t len, int *out_used_renameat2);
int ipc_inotify_init_fd(void);
int ipc_inotify_watch(int fd, const char *path, uint32_t mask);
ssize_t ipc_inotify_next_event(int fd, void *raw_buf, size_t cap, int timeout_ms);
int ipc_file_oTMPFILE_probe(const char *dir);

#endif
