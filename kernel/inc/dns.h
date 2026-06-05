#ifndef DNS_H
#define DNS_H

#include "stdint.h"

// =============================================================================
// DNS RESOLVER  (RFC 1035)
//
// Sends a UDP query to a DNS server and parses the A record response.
// Uses the kernel's existing UDP stack directly (no ksocket needed for the resolver itself — it runs entirely in kernel context).
// Usage:
//   uint32_t ip = dns_resolve("example.com");
//   if (ip == 0) { /* failed */ }
//   // ip is in the same byte order as MAKE_IP / wire format
// =============================================================================

// DNS server to query.  8.8.8.8 in MAKE_IP wire byte order.
// MAKE_IP(8,8,8,8) on little-endian x86 = (8<<0)|(8<<8)|(8<<16)|(8<<24)
// = 0x08080808.  In our MAKE_IP convention:
//   MAKE_IP(a,b,c,d) = (d<<24)|(c<<16)|(b<<8)|a
//   MAKE_IP(8,8,8,8) = (8<<24)|(8<<16)|(8<<8)|8 = 0x08080808
#define DNS_SERVER_IP   0x08080808   // 8.8.8.8 in MAKE_IP wire byte order
#define DNS_SERVER_PORT 53
#define DNS_LOCAL_PORT  1053         // ephemeral source port for DNS queries

// Maximum hostname length we'll resolve
#define DNS_MAX_HOSTNAME 253

// DNS cache — avoids re-querying the same hostname repeatedly
#define DNS_CACHE_SIZE 16

// Timeout: how many scheduler ticks to wait for a DNS response
#define DNS_TIMEOUT_TICKS 300        // ~3 seconds at 100 Hz

// =============================================================================
// DNS WIRE STRUCTURES  (RFC 1035)
// =============================================================================

// DNS message header — 12 bytes
struct dns_header {
    uint16_t id;        // transaction ID — we match this in the response
    uint16_t flags;     // QR|Opcode|AA|TC|RD|RA|Z|RCODE
    uint16_t qdcount;   // number of questions
    uint16_t ancount;   // number of answers
    uint16_t nscount;   // number of authority records
    uint16_t arcount;   // number of additional records
} __attribute__((packed));

// DNS flag field bit positions
#define DNS_FLAG_QR     (1 << 15) // 0=query, 1=response
#define DNS_FLAG_RD     (1 << 8) // recursion desired asking the server to perform recursive resolution on our behalf
#define DNS_FLAG_RA     (1 << 7) // recursion available asking the server if it supports recursive queries

// DNS question section — follows the header and the QNAME
struct dns_question_fixed {
    uint16_t qtype;     // 1 = A record meaning we want an IPv4 address
    uint16_t qclass;    // 1 = IN (internet)
} __attribute__((packed));

// DNS resource record fixed fields — follows the NAME field in answers
struct dns_rr_fixed {
    uint16_t type;      // 1 = A
    uint16_t rclass;    // 1 = IN
    uint32_t ttl;       // seconds the answer may be cached
    uint16_t rdlength;  // length of RDATA technically is variable, but for A records it's always 4
} __attribute__((packed));

// DNS record types
#define DNS_TYPE_A      1 //ipv4 address record
#define DNS_CLASS_IN    1 //internet class

// =============================================================================
// DNS CACHE ENTRY
// =============================================================================

struct dns_cache_entry {
    char     hostname[DNS_MAX_HOSTNAME + 1];
    uint32_t ip;        // resolved IP in wire byte order; 0 = empty slot
};

// =============================================================================
// PUBLIC API
// =============================================================================

// Initialise DNS cache.  Call once at boot.
void     dns_init(void);

// Resolve hostname to IPv4 address.
// Returns the IP in wire byte order (same as MAKE_IP) on success, 0 on failure.
// Results are cached — repeated calls for the same hostname return instantly.
uint32_t dns_resolve(const char *hostname);

// Flush the DNS cache (useful after a network change).
void     dns_cache_flush(void);

// Called from the UDP layer when a packet arrives on DNS_LOCAL_PORT.
// You must register this with udp_bind(DNS_LOCAL_PORT, dns_udp_handler)
// during kernel init.
void dns_udp_handler(uint8_t  *data,uint16_t  len,uint16_t  src_port,uint32_t  src_ip);

#endif // DNS_H