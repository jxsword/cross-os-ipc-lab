#ifndef IPC_LAB_DBUS_WIRE_H
#define IPC_LAB_DBUS_WIRE_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define IPC_DBUS_TYPE_METHOD_CALL 1
#define IPC_DBUS_TYPE_METHOD_RETURN 2
#define IPC_DBUS_TYPE_ERROR 3
#define IPC_DBUS_TYPE_SIGNAL 4

#define IPC_DBUS_HDR_PATH 1
#define IPC_DBUS_HDR_INTERFACE 2
#define IPC_DBUS_HDR_MEMBER 3
#define IPC_DBUS_HDR_ERROR_NAME 4
#define IPC_DBUS_HDR_REPLY_SERIAL 5

typedef struct {
    uint8_t type;
    uint8_t flags;
    uint32_t serial;
    uint32_t reply_serial;
    char path[128];
    char interface[128];
    char member[128];
    char body[512];
    size_t body_len;
} ipc_dbus_msg;

int ipc_dbus_sasl_client(int fd, char *guid_out, size_t guid_cap);
int ipc_dbus_sasl_server(int fd, const char *guid);
ssize_t ipc_dbus_message_encode(const ipc_dbus_msg *msg,
                                unsigned char *out, size_t cap);
int ipc_dbus_message_decode(const unsigned char *buf, size_t len,
                            ipc_dbus_msg *out);
int ipc_dbus_binder_probe(void);

#endif
