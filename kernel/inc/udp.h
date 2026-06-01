#ifndef UDP_H
#define UDP_H

#include "stdint.h"

// Forward declaration — udp_handle_packet needs ip_header but we don't want
// to pull all of e1000.h into every file that includes udp.h.
struct ip_header;

// =============================================================================
// CONSTANTS
// =============================================================================

#define PROTO_UDP 17

// Maximum simultaneous UDP port bindings.  A small linear table is far cheaper
// than a 65536-entry pointer array (which would waste 256 KB of kernel memory
// for a table that is almost entirely NULL).  16 slots is enough for any
// reasonable set of kernel services (echo, DNS stub, DHCP, custom RPCs…).
#define UDP_MAX_SOCKETS 16

// Maximum UDP payload we will ever send or receive.
// Frame = ETH(14) + IP(20) + UDP(8) + payload.
// TX_BUFFER_SIZE = 2048, so max payload = 2048 - 14 - 20 - 8 = 2006 bytes.
#define UDP_MAX_PAYLOAD 2006

// =============================================================================
// UDP WIRE HEADER  (RFC 768)
//
//  0               1               2               3
//  0 1 2 3 4 5 6 7 0 1 2 3 4 5 6 7 0 1 2 3 4 5 6 7 0 1 2 3 4 5 6 7
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |          Source Port          |       Destination Port        |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
// |            Length             |           Checksum            |
// +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
//
// All fields are in network byte order (big-endian).
// Length covers UDP header + data (minimum 8).
// Checksum covers a 12-byte pseudo-header prepended in software (see udp.c).
// =============================================================================

struct udp_header
{
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t length;   // sizeof(udp_header) + data_len, in network byte order
    uint16_t checksum; // ones-complement over pseudo-header + UDP header + data
} __attribute__((packed));

// =============================================================================
// UDP PSEUDO-HEADER  (used only for checksum calculation, never transmitted)
//
// RFC 768 requires the checksum to cover a 12-byte virtual header that includes
// the source and destination IP addresses, the protocol number, and the UDP
// length.  This ties the UDP checksum to the correct endpoints, so a misdelivered
// datagram whose IP header was silently corrupted will still be rejected.
//
//  +-----------+-----------+-----------+-----------+
//  |         Source IP Address (32 bits)           |
//  +-----------+-----------+-----------+-----------+
//  |       Destination IP Address (32 bits)        |
//  +-----------+-----------+-----------+-----------+
//  |   Zero    | Protocol  |    UDP Length (16)    |
//  +-----------+-----------+-----------+-----------+
// =============================================================================

struct udp_pseudo_header
{
    uint32_t src_ip;
    uint32_t dst_ip;
    uint8_t zero;        // always 0
    uint8_t protocol;    // PROTO_UDP = 17
    uint16_t udp_length; // same value as udp_header.length
} __attribute__((packed));

// =============================================================================
// ARP CACHE
//
// A minimal flat table mapping IPv4 address → MAC address.  Entries are
// populated automatically whenever the kernel receives an ARP request
// (arp_handle_packet calls arp_cache_update) or an ARP reply.
//
// Lookup is O(n) over ARP_CACHE_SIZE entries.  For a single-guest kernel
// talking to one host this is completely fine.
// =============================================================================

#define ARP_CACHE_SIZE 16



struct arp_cache_entry
{
    uint32_t ip;           // IPv4 address in host/wire byte order (same as MAKE_IP)
    uint8_t mac[6];        // Ethernet MAC address
    uint8_t valid;         // 1 = entry is populated, 0 = free slot
    uint8_t pending;       // NEW: ARP request sent, waiting for reply
    uint32_t timestamp; // NEW: tick count when request was sent
};

// Called from arp_handle_packet whenever we see any ARP packet (request or
// reply) — we learn the sender's IP→MAC mapping for free.
void arp_cache_update(uint32_t ip, const uint8_t *mac);

// Returns a pointer to the 6-byte MAC for the given IP, or NULL on miss.
// The pointer is into the static cache table and is valid until the next
// arp_cache_update call — callers must copy it before yielding.
uint8_t *arp_cache_lookup(uint32_t ip);

// =============================================================================
// UDP SOCKET TABLE
// =============================================================================

// Callback signature for a port handler.
//
//   data     — pointer to the UDP payload bytes (no header)
//   len      — number of payload bytes
//   src_port — sender's UDP port (host byte order)
//   src_ip   — sender's IPv4 address (same byte order as MAKE_IP / wire)
//
typedef void (*udp_handler_t)(
    uint8_t *data,
    uint16_t len,
    uint16_t src_port,
    uint32_t src_ip);

// =============================================================================
// PUBLIC API
// =============================================================================

// Zero the socket table.  Call once during driver init.
void udp_init(void);

void arp_cache_set_pending(uint32_t ip);  // NEW

// Register a handler for incoming datagrams on dst_port (host byte order).
// Returns 0 on success, -1 if the table is full.
int udp_bind(uint16_t port, udp_handler_t handler);

// Remove the binding for port.  Silently ignored if port was not bound.
void udp_unbind(uint16_t port);

// Called by ip_handle_packet when protocol == PROTO_UDP.
// Parses the UDP header, validates length, looks up the handler, calls it.
void udp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);

// Build and transmit a UDP datagram.
//
//   dst_ip   — destination IPv4 (same byte order as MAKE_IP / wire)
//   src_port — our source port (host byte order)
//   dst_port — destination port (host byte order)
//   data     — payload bytes
//   data_len — payload length (must be <= UDP_MAX_PAYLOAD)
//
// Returns 0 on success, -1 on error (ARP miss, packet too large, TX ring full).
int udp_send(
    uint32_t dst_ip,
    uint16_t src_port,
    uint16_t dst_port,
    const void *data,
    uint16_t data_len);

// Built-in echo service: bind to port 1234 with udp_bind(1234, udp_echo_service)
// and every received datagram will be sent straight back to the sender.
// Test from the host: echo "hello" | nc -u 192.168.1.50 1234
void udp_echo_service(
    uint8_t *data,
    uint16_t len,
    uint16_t src_port,
    uint32_t src_ip);

#endif // UDP_H