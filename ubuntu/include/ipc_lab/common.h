#ifndef IPC_LAB_COMMON_H
#define IPC_LAB_COMMON_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define IPC_LAB_NAME_MAX 96
#define IPC_LAB_TIMEOUT_MS 5000
#define IPC_LAB_LONG_TIMEOUT_MS 15000

void ipc_lab_unique_name(char *buf, size_t cap, const char *module);
char *ipc_lab_temp_dir(char *buf, size_t cap);
void ipc_lab_cleanup_temp_dir(const char *dir);
int ipc_lab_keep_temp(void);
int ipc_lab_now_ms(void);
void ipc_lab_sleep_ms(int ms);
int ipc_lab_wait_readable(int fd, int timeout_ms);
ssize_t ipc_lab_read_exact(int fd, void *buf, size_t len);
ssize_t ipc_lab_write_exact(int fd, const void *buf, size_t len);
int ipc_lab_set_nonblock(int fd);
int ipc_lab_parse_int(const char *s, int *out);

#endif
