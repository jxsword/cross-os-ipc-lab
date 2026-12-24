#ifndef IPC_LAB_WINSOCK_IPC_H
#define IPC_LAB_WINSOCK_IPC_H

/* winsock2.h/ws2tcpip.h must precede windows.h (pulled in by common.h). */
#include <winsock2.h>
#include <ws2tcpip.h>

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M06 Winsock TCP/UDP loopback (IPv4 and IPv6). */
BOOL ipc_winsock_init(DWORD *err_out);
void ipc_winsock_cleanup(void);

/* Creates a listening TCP socket on 127.0.0.1 (v4) or ::1 (v6) with a system
 * chosen port; *port_out receives the port. */
SOCKET ipc_tcp_listen(int family, WORD *port_out, DWORD *err_out);

/* Accepts one connection (blocking with timeout via select). */
SOCKET ipc_tcp_accept(SOCKET listen_socket, DWORD timeout_ms, DWORD *err_out);

SOCKET ipc_tcp_connect(int family, WORD port, DWORD timeout_ms, DWORD *err_out);

BOOL ipc_udp_bind(SOCKET *out, int family, DWORD *err_out);

/* Sends all bytes; returns FALSE with *err_out == WSAETIMEDOUT on timeout. */
BOOL ipc_send_all(SOCKET s, const void *buf, DWORD len, DWORD timeout_ms,
                  DWORD *err_out);
BOOL ipc_recv_exact(SOCKET s, void *buf, DWORD len, DWORD timeout_ms,
                   DWORD *err_out);

#endif /* IPC_LAB_WINSOCK_IPC_H */
