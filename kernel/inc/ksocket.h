#ifndef KSOCKET_H
#define KSOCKET_H

#include "stdint.h"

// =============================================================================
// KERNEL SOCKET LAYER
//
// Bridges the POSIX-style file descriptor API (what userspace sees) to the
// underlying TCP and UDP engines already implemented in tcp.c / udp.c.
//
// How it fits into the existing system:
//
//   User program calls sys_socket() → kernel allocates a ksocket_t entry
//   User program calls sys_connect() → kernel calls tcp handshake
//   User program calls sys_send/recv() → kernel calls tcp_send / blocks on data
//   sys_close() on a socket FD → kernel calls tcp_close / udp_unbind
//
// The ksocket table is separate from the VFS fd_table.  When a socket syscall
// is made, the kernel allocates a ksocket slot AND installs a special
// "socket node" into the task's fd_table so that existing sys_read/sys_write
// calls on the fd number work transparently.
// =============================================================================

// Socket domains (mirrors POSIX AF_* values userspace will pass)
#define AF_INET     2

// Socket types
#define SOCK_STREAM 1       // TCP
#define SOCK_DGRAM  2       // UDP

// Socket states — tracks where in the connection lifecycle this socket is
typedef enum {
    KSOCK_FREE        = 0,  // slot is available
    KSOCK_CREATED     = 1,  // socket() called, not yet bound/connected
    KSOCK_BOUND       = 2,  // bind() called (server side)
    KSOCK_LISTENING   = 3,  // listen() called, accepting connections
    KSOCK_CONNECTING  = 4,  // connect() in progress (SYN sent)
    KSOCK_CONNECTED   = 5,  // fully established
    KSOCK_CLOSING     = 6,  // close() called, FIN in flight
} ksock_state_t;

// Maximum kernel sockets.  Each socket entry is small (~4 KB for the RX
// buffer) so 32 sockets = 128 KB — fine for our kernel.
#define KSOCKET_MAX 32

// Per-socket receive ring buffer.
// Data arriving from the network is stored here until userspace calls recv().
// Uses a simple head/tail ring so no memmove is needed on drain.
#define KSOCK_RXBUF_SIZE 16384
#define KSOCK_RXBUF_MASK (KSOCK_RXBUF_SIZE - 1)

// =============================================================================
// KERNEL SOCKET DESCRIPTOR
// =============================================================================

typedef struct {
    ksock_state_t state;

    int  domain;        // AF_INET
    int  type;          // SOCK_STREAM or SOCK_DGRAM

    // Addressing
    uint32_t local_ip;      // our IP (KERNEL_STATIC_IP)
    uint16_t local_port;    // our port (host byte order)
    uint32_t remote_ip;     // peer IP (host byte order, same as MAKE_IP)
    uint16_t remote_port;   // peer port (host byte order)

    // For SOCK_STREAM: index into the tcp_socket table (tcp.c)
    // For SOCK_DGRAM:  the bound port number (used to find the udp handler)
    int tcp_sock_id;    // -1 if not used

    // Receive buffer — filled by tcp_on_data / udp handler callbacks,
    // drained by sys_recv.
    uint8_t  rxbuf[KSOCK_RXBUF_SIZE];
    uint16_t rx_head;   // consumer index (sys_recv advances this)
    uint16_t rx_tail;   // producer index (network callbacks advance this)
    uint16_t rx_len;    // bytes available to read

    // Which task is blocked waiting for data (-1 = nobody waiting)
    int      waiting_pid;
} ksocket_t;

// =============================================================================
// PUBLIC API — called from syscall.c
// =============================================================================

// Initialise the kernel socket table.  Call once at boot.
void ksocket_init(void);

// Allocate a new kernel socket.
// Returns a ksocket index (>= 0) on success, -1 on failure.
int  ksocket_create(int domain, int type, int protocol);

// Connect a SOCK_STREAM socket to a remote endpoint.
// Initiates the TCP three-way handshake.
// Returns 0 on success (ESTABLISHED), -1 on error.
int  ksocket_connect(int ksock_id, uint32_t dst_ip, uint16_t dst_port);

// Bind a SOCK_DGRAM or SOCK_STREAM socket to a local port.
int  ksocket_bind(int ksock_id, uint16_t local_port);

// Put a SOCK_STREAM socket into listen state.
// Returns 0 on success, -1 on error.
int  ksocket_listen(int ksock_id);

// Send data on a connected socket.
// Returns bytes sent on success, -1 on error.
int  ksocket_send(int ksock_id, const void *data, uint16_t len);

// Receive data from a connected socket.
// Blocks (yields) until data is available or the connection closes.
// Returns bytes received, 0 on connection closed, -1 on error.
int  ksocket_recv(int ksock_id, void *buf, uint16_t max_len);

// Close a socket — initiates TCP FIN or releases UDP binding.
void ksocket_close(int ksock_id);

// Push received bytes into the socket's ring buffer.
// Called from tcp_on_data / udp handler — NOT from userspace.
void ksocket_push_data(int ksock_id, const uint8_t *data, uint16_t len);

// Called when the TCP connection is torn down.
void ksocket_notify_close(int ksock_id);

// Look up a ksocket by its TCP sock_id (used in callbacks).
int  ksocket_find_by_tcp(int tcp_sock_id);

// Look up a ksocket by its local UDP port.
int  ksocket_find_by_udp_port(uint16_t port);

// Return a pointer to a ksocket entry (for direct field access in syscall.c).
ksocket_t *ksocket_get(int ksock_id);

#endif // KSOCKET_H