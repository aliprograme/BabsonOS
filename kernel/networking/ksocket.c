#include "ksocket.h"
#include "tcp.h"
#include "udp.h"
#include "e1000.h"
#include "task.h"
#include "stdio.h"

// =============================================================================
// SOCKET TABLE
// =============================================================================

static ksocket_t ksockets[KSOCKET_MAX];


// =============================================================================
// INTERNAL HELPERS
// =============================================================================

static void ksock_memset(void *dst, uint8_t val, uint32_t len)
{
    uint8_t *d = (uint8_t *)dst;
    for (uint32_t i = 0; i < len; i++)
        d[i] = val;
}


// =============================================================================
// INTERNAL HELPERS
// =============================================================================

// Declare your task scheduler's native transition point at the top of the file
extern uint32_t schedule(uint32_t context);

static void inline sys_yield(void) {
    // Trigger a proper context switch via the syscall interrupt.
    // This ensures that the current registers are saved and the scheduler
    // can switch to a new task stack and address space safely.
    __asm__ volatile("int $0x80" : : "a"(15)); // SYS_YIELD
}
// =============================================================================
// TCP CALLBACKS
//
// These are registered with the TCP engine when a socket connects or listens.
// They run in interrupt/kernel context and must not block.
//
// The callback signature matches tcp_on_data_t / tcp_on_close_t from tcp.h.
// We use a per-socket callback so we can identify which ksocket to push
// data into.  Since TCP callbacks only receive a tcp_sock_id, we reverse-
// look up the ksocket from that id.
// =============================================================================

// Generic on_data callback — find the ksocket that owns this tcp connection
// and push the received bytes into its ring buffer.
static void ksock_tcp_on_data(int tcp_sock_id,
                               const uint8_t *data,
                               uint16_t len)
{
    int ksock_id = ksocket_find_by_tcp(tcp_sock_id);
    if (ksock_id < 0) {
        // printf("[KSOCK]: on_data: no ksocket for tcp_sock %d\n", tcp_sock_id);
        return;
    }
    ksocket_push_data(ksock_id, data, len);
}

// Generic on_close callback — mark the ksocket as closing and wake any
// blocked recv() call so it can return 0 (EOF) to the user program.
static void ksock_tcp_on_close(int tcp_sock_id)
{
    int ksock_id = ksocket_find_by_tcp(tcp_sock_id);
    if (ksock_id < 0)
        return;

    ksocket_notify_close(ksock_id);
}

// =============================================================================
// UDP CALLBACK
//
// Registered with udp_bind() when a SOCK_DGRAM socket is bound.
// Pushes payload bytes into the ksocket's ring buffer.
// =============================================================================

static void ksock_udp_on_data(uint8_t  *data,
                               uint16_t  len,
                               uint16_t  src_port,
                               uint32_t  src_ip)
{
    // Find the ksocket bound to the destination port.
    // The UDP layer doesn't pass dst_port to us here, but we can find it
    // by scanning — in practice only one socket is bound per port.
    (void)src_port;
    (void)src_ip;

    // We find the right socket via a global scan (only a few sockets exist).
    for (int i = 0; i < KSOCKET_MAX; i++) {
        ksocket_t *s = &ksockets[i];
        if (s->state  != KSOCK_FREE  &&
            s->type   == SOCK_DGRAM  &&
            s->local_port > 0)
        {
            ksocket_push_data(i, data, len);
            return;
        }
    }
}

// =============================================================================
// PUBLIC API — INIT
// =============================================================================

void ksocket_init(void)
{
    ksock_memset(ksockets, 0, sizeof(ksockets));
    for (int i = 0; i < KSOCKET_MAX; i++) {
        ksockets[i].state      = KSOCK_FREE;
        ksockets[i].tcp_sock_id = -1;
        ksockets[i].waiting_pid = -1;
    }
    printf("[KSOCK]: initialized (%d slots)\n", KSOCKET_MAX);
}

// =============================================================================
// PUBLIC API — CREATE
// =============================================================================

int ksocket_create(int domain, int type, int protocol)
{
    (void)protocol;

    if (domain != AF_INET) {
        printf("[KSOCK]: only AF_INET supported\n");
        return -1;
    }
    if (type != SOCK_STREAM && type != SOCK_DGRAM) {
        printf("[KSOCK]: only SOCK_STREAM and SOCK_DGRAM supported\n");
        return -1;
    }

    for (int i = 0; i < KSOCKET_MAX; i++) {
        if (ksockets[i].state == KSOCK_FREE) {
            ksock_memset(&ksockets[i], 0, sizeof(ksocket_t));
            ksockets[i].state       = KSOCK_CREATED;
            ksockets[i].domain      = domain;
            ksockets[i].type        = type;
            ksockets[i].tcp_sock_id = -1;
            ksockets[i].waiting_pid = -1;
            // printf("[KSOCK]: created slot %d type=%s\n",
            //        i, type == SOCK_STREAM ? "TCP" : "UDP");
            return i;
        }
    }

    printf("[KSOCK]: create failed — table full\n");
    return -1;
}

// =============================================================================
// PUBLIC API — BIND
// =============================================================================

int ksocket_bind(int ksock_id, uint16_t local_port)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return -1;

    ksocket_t *s = &ksockets[ksock_id];
    s->local_port = local_port;
    s->state      = KSOCK_BOUND;

    // printf("[KSOCK]: slot %d bound to port %u\n", ksock_id, local_port);
    return 0;
}

// =============================================================================
// PUBLIC API — LISTEN
// =============================================================================

int ksocket_listen(int ksock_id)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return -1;

    ksocket_t *s = &ksockets[ksock_id];

    if (s->type != SOCK_STREAM) {
        // printf("[KSOCK]: listen on non-TCP socket\n");
        return -1;
    }
    if (s->local_port == 0) {
        // printf("[KSOCK]: listen: no port bound\n");
        return -1;
    }

    // Register with the TCP engine.
    int tcp_id = tcp_listen(s->local_port,
                             ksock_tcp_on_data,
                             ksock_tcp_on_close);
    if (tcp_id < 0) {
        printf("[KSOCK]: tcp_listen failed for port %u\n", s->local_port);
        return -1;
    }

    s->tcp_sock_id = tcp_id;
    s->state       = KSOCK_LISTENING;
    // printf("[KSOCK]: slot %d listening on port %u (tcp_id=%d)\n",
    //        ksock_id, s->local_port, tcp_id);
    return 0;
}

// =============================================================================
// PUBLIC API — CONNECT
//
// Initiates a TCP three-way handshake to dst_ip:dst_port.
//
// Because our TCP stack is interrupt-driven, we can't block here waiting for
// ESTABLISHED — the scheduler needs to run for the SYN-ACK to arrive.
// We spin-yield until the TCP socket reaches ESTABLISHED or times out.
//
// dst_ip is in the same byte order as MAKE_IP / wire format (little-endian
// representation of the big-endian value — same as everywhere in the stack).
// =============================================================================

int ksocket_connect(int ksock_id, uint32_t dst_ip, uint16_t dst_port)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return -1;

    ksocket_t *s = &ksockets[ksock_id];

    if (s->type != SOCK_STREAM) {
        printf("[KSOCK]: connect on non-TCP socket\n");
        return -1;
    }

    s->remote_ip   = dst_ip;
    s->remote_port = dst_port;
    s->state       = KSOCK_CONNECTING;

    // Pick an ephemeral source port if none was bound.
    if (s->local_port == 0) {
        // Simple ephemeral port allocation — start at 49152 (RFC 6335).
        static uint16_t ephemeral = 49152;
        s->local_port = ephemeral++;
        if (ephemeral == 0) ephemeral = 49152;
    }

    // Ask the TCP engine to open an active connection.
    // tcp_connect() sends SYN and returns the tcp_sock_id.
    int tcp_id = tcp_connect(dst_ip, s->local_port, dst_port,
                              ksock_tcp_on_data,
                              ksock_tcp_on_close);
    if (tcp_id < 0) {
        printf("[KSOCK]: tcp_connect failed\n");
        s->state = KSOCK_CREATED;
        return -1;
    }

    s->tcp_sock_id = tcp_id;

    // Yield until ESTABLISHED or timeout.
    int timeout = 500;   // ticks
    while (timeout-- > 0) {
        tcp_state_t st = tcp_get_state(tcp_id);
        if (st == TCP_ESTABLISHED) {
            s->state = KSOCK_CONNECTED;
            // printf("[KSOCK]: slot %d connected to 0x%x:%u\n",
            //        ksock_id, dst_ip, dst_port);
            return 0;
        }
        if (st == TCP_CLOSED) {
            printf("[KSOCK]: connect: TCP closed before ESTABLISHED\n");
            s->state = KSOCK_FREE;
            return -1;
        }
        sys_yield();
    }

    printf("[KSOCK]: connect timeout\n");
    s->state = KSOCK_FREE;
    return -1;
}

// =============================================================================
// PUBLIC API — SEND
// =============================================================================

int ksocket_send(int ksock_id, const void *data, uint16_t len)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return -1;

    ksocket_t *s = &ksockets[ksock_id];

    if (s->type == SOCK_STREAM) {
        if (s->state != KSOCK_CONNECTED) {
            printf("[KSOCK]: send on non-connected TCP socket %d\n", ksock_id);
            return -1;
        }
        return tcp_send(s->tcp_sock_id, data, len);
    }

    if (s->type == SOCK_DGRAM) {
        return udp_send(s->remote_ip,
                        s->local_port,
                        s->remote_port,
                        data, len);
    }

    return -1;
}

// =============================================================================
// PUBLIC API — RECV
//
// Drain bytes from the ring buffer.  If empty, yield until data arrives.
// Returns bytes copied, 0 on connection closed, -1 on error.
// =============================================================================

int ksocket_recv(int ksock_id, void *buf, uint16_t max_len)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return -1;

    ksocket_t *s = &ksockets[ksock_id];

    // Block (yield) until data arrives or the connection closes.
    while (s->rx_len == 0) {
        if (s->state == KSOCK_FREE || s->state == KSOCK_CLOSING) {
            // Connection closed and no more data — return EOF.
            return 0;
        }
        // Record which task is waiting so ksocket_push_data can wake it.
        s->waiting_pid = currentTask->id;
        sys_yield();
        s->waiting_pid = -1;
    }

    // Drain up to max_len bytes from the ring buffer.
    uint8_t *out    = (uint8_t *)buf;
    uint16_t copied = 0;

    while (copied < max_len && s->rx_len > 0) {
        out[copied++] = s->rxbuf[s->rx_head];
        s->rx_head    = (s->rx_head + 1) & KSOCK_RXBUF_MASK;
        s->rx_len--;
    }

    return (int)copied;
}

// =============================================================================
// PUBLIC API — CLOSE
// =============================================================================

void ksocket_close(int ksock_id)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return;

    ksocket_t *s = &ksockets[ksock_id];

    if (s->type == SOCK_STREAM && s->tcp_sock_id >= 0) {
        tcp_close(s->tcp_sock_id);
        s->tcp_sock_id = -1;
    }

    if (s->type == SOCK_DGRAM && s->local_port > 0) {
        udp_unbind(s->local_port);
        s->local_port = 0;
    }

    s->state = KSOCK_FREE;
    printf("[KSOCK]: slot %d closed\n", ksock_id);
}

// =============================================================================
// INTERNAL — PUSH DATA INTO RING BUFFER
//
// Called from TCP/UDP callbacks (interrupt context).
// Must never block.
// =============================================================================

void ksocket_push_data(int ksock_id, const uint8_t *data, uint16_t len)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return;

    ksocket_t *s = &ksockets[ksock_id];

    for (uint16_t i = 0; i < len; i++) {
        if (s->rx_len >= KSOCK_RXBUF_SIZE) {
            // printf("[KSOCK]: slot %d RX buffer full — dropping %u bytes\n",
            //        ksock_id, len - i);
            break;
        }
        s->rxbuf[s->rx_tail] = data[i];
        s->rx_tail = (s->rx_tail + 1) & KSOCK_RXBUF_MASK;
        s->rx_len++;
    }

    // If a task is blocked in ksocket_recv, it will see rx_len > 0 on its
    // next scheduler wakeup — no explicit wakeup needed with a yield-based
    // blocking model.
    (void)s->waiting_pid;
}

// =============================================================================
// INTERNAL — NOTIFY CLOSE
// =============================================================================

void ksocket_notify_close(int ksock_id)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return;

    ksockets[ksock_id].state = KSOCK_CLOSING;
    // printf("[KSOCK]: slot %d connection closed by remote\n", ksock_id);
}

// =============================================================================
// LOOKUP HELPERS
// =============================================================================

int ksocket_find_by_tcp(int tcp_sock_id)
{
    for (int i = 0; i < KSOCKET_MAX; i++) {
        if (ksockets[i].state != KSOCK_FREE &&
            ksockets[i].tcp_sock_id == tcp_sock_id)
            return i;
    }
    return -1;
}

int ksocket_find_by_udp_port(uint16_t port)
{
    for (int i = 0; i < KSOCKET_MAX; i++) {
        if (ksockets[i].state  != KSOCK_FREE &&
            ksockets[i].type   == SOCK_DGRAM &&
            ksockets[i].local_port == port)
            return i;
    }
    return -1;
}

ksocket_t *ksocket_get(int ksock_id)
{
    if (ksock_id < 0 || ksock_id >= KSOCKET_MAX)
        return 0;
    return &ksockets[ksock_id];
}