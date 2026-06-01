#ifndef TCP_H
#define TCP_H

#include "stdint.h"

// Forward declarations — avoid pulling e1000.h into every file that uses tcp.h
struct ip_header;
struct eth_header;

// =============================================================================
// CONSTANTS
// =============================================================================

#define PROTO_TCP           6

// Maximum simultaneous TCP connections.  Each socket holds two 2 KB buffers
// (TX + RX), so 16 sockets = 64 KB of buffer space — acceptable for a kernel.
#define TCP_MAX_SOCKETS     16

// TX and RX ring buffer sizes per socket.  Must be a power of two so the
// modulo wrapping reduces to a cheap bitwise AND.
#define TCP_BUF_SIZE        2048
#define TCP_BUF_MASK        (TCP_BUF_SIZE - 1)

// Maximum Segment Size we advertise in our SYN/SYN-ACK.
// 1460 = 1500 (Ethernet MTU) - 20 (IP) - 20 (TCP).
#define TCP_MSS             1460

// How many timer ticks (calls to tcp_tick()) before we retransmit an
// unacknowledged segment.  At ~10 ms per tick this is ~500 ms.
#define TCP_RETRANSMIT_TICKS  50

// How many retransmit attempts before we give up and close the connection.
#define TCP_MAX_RETRANSMITS    5

// TIME_WAIT duration: 2 × MSL.  MSL is typically 60 s; we use a shorter
// value (200 ticks ≈ 2 s) to keep the kernel socket table from stalling.
#define TCP_TIMEWAIT_TICKS   200

// Default receive window we advertise (how many bytes the sender may have
// in flight before waiting for an ACK).
#define TCP_WINDOW_SIZE     TCP_BUF_SIZE

// =============================================================================
// TCP WIRE HEADER  (RFC 793)
//
//  0                   1                   2                   3
//  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |          Source Port          |       Destination Port        |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |                        Sequence Number                        |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |                    Acknowledgment Number                      |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |  Data |           |U|A|P|R|S|F|                               |
// | Offset| Reserved  |R|C|S|S|Y|I|            Window            |
// |       |           |G|K|H|T|N|N|                               |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |           Checksum            |         Urgent Pointer        |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |                    Options (if data offset > 5)               |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
//
// All multi-byte fields are in network byte order (big-endian).
// =============================================================================

struct tcp_header {
    uint16_t src_port;
    uint16_t dst_port;
    uint32_t seq_num;       // sequence number of the first data byte in this segment
    uint32_t ack_num;       // if ACK flag set: next seq number the sender expects
    uint8_t  data_offset;   // [7:4] header length in 32-bit words; [3:0] reserved
    uint8_t  flags;         // control bits (see TCP_FLAG_* below)
    uint16_t window;        // receive window in bytes
    uint16_t checksum;      // ones-complement over pseudo-header + TCP segment
    uint16_t urgent_ptr;    // only meaningful when URG flag is set
} __attribute__((packed));

// TCP flag bits inside tcp_header.flags
#define TCP_FLAG_FIN  (1 << 0)   // no more data from sender
#define TCP_FLAG_SYN  (1 << 1)   // synchronise sequence numbers
#define TCP_FLAG_RST  (1 << 2)   // reset the connection
#define TCP_FLAG_PSH  (1 << 3)   // push buffered data to the application
#define TCP_FLAG_ACK  (1 << 4)   // acknowledgment field is valid
#define TCP_FLAG_URG  (1 << 5)   // urgent pointer field is valid

// Convenience: data offset for a plain 20-byte header (no options).
// Value 5 means "5 × 4 = 20 bytes".  Stored in the high nibble.
#define TCP_DATA_OFFSET_NO_OPTIONS  (5 << 4)

// =============================================================================
// TCP PSEUDO-HEADER  (used only for checksum, never transmitted)
//
// Identical structure to the UDP pseudo-header — src IP, dst IP, zero byte,
// protocol (6 for TCP), and the TCP segment length (header + data).
// =============================================================================

struct tcp_pseudo_header {
    uint32_t src_ip;
    uint32_t dst_ip;
    uint8_t  zero;
    uint8_t  protocol;      // PROTO_TCP = 6
    uint16_t tcp_length;    // sizeof(tcp_header) + data length, network byte order
} __attribute__((packed));

// =============================================================================
// TCP STATE MACHINE
//
// We implement the subset of RFC 793 states needed to run a passive server
// (something that listens, accepts connections, exchanges data, and closes).
//
// Active-open states (SYN_SENT) are included so you can add client-side
// connect() later without restructuring the state machine.
// =============================================================================

typedef enum {
    TCP_CLOSED      = 0,  // no connection; socket slot is free
    TCP_LISTEN      = 1,  // waiting for a SYN (server side)
    TCP_SYN_RCVD    = 2,  // received SYN, sent SYN-ACK, waiting for ACK
    TCP_SYN_SENT    = 3,  // sent SYN, waiting for SYN-ACK (client side)
    TCP_ESTABLISHED = 4,  // connection open; data can flow in both directions
    TCP_FIN_WAIT_1  = 5,  // we sent FIN, waiting for ACK
    TCP_FIN_WAIT_2  = 6,  // our FIN was ACK'd, waiting for remote FIN
    TCP_CLOSE_WAIT  = 7,  // remote sent FIN; we ACK'd; app must call tcp_close()
    TCP_LAST_ACK    = 8,  // we sent FIN after CLOSE_WAIT; waiting for final ACK
    TCP_TIME_WAIT   = 9,  // waiting 2×MSL before declaring socket fully closed
} tcp_state_t;

// Human-readable state names — useful for debug prints.
static inline const char *tcp_state_name(tcp_state_t s) {
    switch (s) {
    case TCP_CLOSED:      return "CLOSED";
    case TCP_LISTEN:      return "LISTEN";
    case TCP_SYN_RCVD:   return "SYN_RCVD";
    case TCP_SYN_SENT:   return "SYN_SENT";
    case TCP_ESTABLISHED: return "ESTABLISHED";
    case TCP_FIN_WAIT_1:  return "FIN_WAIT_1";
    case TCP_FIN_WAIT_2:  return "FIN_WAIT_2";
    case TCP_CLOSE_WAIT:  return "CLOSE_WAIT";
    case TCP_LAST_ACK:    return "LAST_ACK";
    case TCP_TIME_WAIT:   return "TIME_WAIT";
    default:              return "UNKNOWN";
    }
}

// =============================================================================
// TCP SOCKET
//
// One struct per active or listening connection.  The socket table is a flat
// array of TCP_MAX_SOCKETS entries; state == TCP_CLOSED means the slot is free.
//
// Send-side sequence space:
//   snd_una  — oldest byte sent but not yet acknowledged
//   snd_nxt  — next sequence number to assign to new data
//   snd_wnd  — receiver's advertised window (from the last ACK we received)
//
// Receive-side sequence space:
//   rcv_nxt  — sequence number of the next byte we expect from the remote
//   rcv_wnd  — window we advertise to the remote (TCP_WINDOW_SIZE)
//
// Sequence number arithmetic always uses uint32_t wrapping (modulo 2^32).
// Use the SEQ_LT / SEQ_LEQ macros below for correct comparisons.
// =============================================================================

// Application callbacks — called by the TCP engine when events occur.
// All pointers into data buffers are valid only for the duration of the call.
typedef void (*tcp_on_data_t) (int sock_id, const uint8_t *data, uint16_t len);
typedef void (*tcp_on_close_t)(int sock_id);

struct tcp_socket {
    tcp_state_t state;

    // Addressing
    uint16_t local_port;    // our TCP port (host byte order)
    uint16_t remote_port;   // their TCP port (host byte order)
    uint32_t remote_ip;     // their IPv4 address (wire byte order, same as MAKE_IP)
    uint8_t  remote_mac[6]; // their Ethernet MAC (learned from ARP cache)

    // Send sequence space
    uint32_t snd_una;       // oldest unacknowledged sequence number
    uint32_t snd_nxt;       // next sequence number to send
    uint32_t snd_wnd;       // remote's receive window

    // Receive sequence space
    uint32_t rcv_nxt;       // next expected incoming sequence number
    uint32_t rcv_wnd;       // our receive window (advertised to remote)

    // ISN (Initial Sequence Number) we chose at SYN time — kept for retransmit
    uint32_t iss;

    // TX ring buffer — data the application has written but we haven't
    // fully ACK'd yet.  Implemented as a linear buffer for simplicity;
    // snd_una..snd_nxt maps onto tx_buf[0..tx_len-1].
    uint8_t  tx_buf[TCP_BUF_SIZE];
    uint16_t tx_len;        // bytes currently in tx_buf

    // RX ring buffer — bytes received from the network, not yet read by app.
    uint8_t  rx_buf[TCP_BUF_SIZE];
    uint16_t rx_len;        // bytes currently in rx_buf

    // Retransmission
    int retransmit_timer;   // ticks remaining; 0 = not running
    int retransmit_count;   // how many times we've retransmitted this segment

    // TIME_WAIT countdown
    int timewait_timer;

    // Application callbacks
    tcp_on_data_t  on_data;
    tcp_on_close_t on_close;
};

// =============================================================================
// SEQUENCE NUMBER ARITHMETIC
//
// TCP sequence numbers wrap modulo 2^32.  Standard integer comparisons give
// wrong results when the counter wraps.  These macros do the right thing by
// treating the difference as a signed 32-bit integer.
// =============================================================================

// True if sequence number "a" is strictly before "b"in the sequence space.
#define SEQ_LT(a,b)  ((int32_t)((a) - (b)) <  0)

// True if "a" is before or equal to "b".
#define SEQ_LEQ(a,b) ((int32_t)((a) - (b)) <= 0)

// True if "a" is strictly after "b".
#define SEQ_GT(a,b)  ((int32_t)((a) - (b)) >  0)

// =============================================================================
// PUBLIC API
// =============================================================================

// Initialise the socket table.  Call once at boot, before tcp_listen().
void tcp_init(void);

// Open a listening socket on local_port.  Returns a socket ID (>= 0) on
// success, or -1 if the table is full or the port is already bound.
// on_data  is called whenever the remote sends us data.
// on_close is called when the connection is torn down (either side).
int  tcp_listen(uint16_t local_port,
                tcp_on_data_t  on_data,
                tcp_on_close_t on_close);

// Send len bytes of data on an ESTABLISHED connection.
// Returns 0 on success, -1 if the socket is not ESTABLISHED or the TX
// buffer does not have enough space.
int  tcp_send(int sock_id, const void *data, uint16_t len);

// Initiate a graceful close on sock_id.  Sends FIN and moves the socket
// to FIN_WAIT_1.  Safe to call from inside an on_data callback.
void tcp_close(int sock_id);

// Called by ip_handle_packet when ip->protocol == PROTO_TCP.
void tcp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);

// Call this from your kernel's main loop or timer interrupt at a regular
// interval (e.g. every 10 ms).  Drives retransmission and TIME_WAIT timeouts.
void tcp_tick(void);

// =============================================================================
// BUILT-IN HTTP/1.0 DEMO SERVER
//
// Bind to port 80 with:
//   tcp_listen(80, http_on_data, http_on_close);
//
// Then from your host:
//   curl http://192.168.1.50/
// =============================================================================

void http_on_data (int sock_id, const uint8_t *data, uint16_t len);
void http_on_close(int sock_id);
int tcp_connect(uint32_t       dst_ip,
                uint16_t       src_port,
                uint16_t       dst_port,
                tcp_on_data_t  on_data,
                tcp_on_close_t on_close);
 
// Return the current state of a TCP socket.
tcp_state_t tcp_get_state(int tcp_sock_id);


#endif // TCP_H