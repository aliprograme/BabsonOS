#ifndef ARP_H
#define ARP_H

#include "stdint.h"

#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY   2

struct arp_packet {
    uint16_t hardware_type; // For Ethernet, this is 1
    uint16_t protocol_type; // For IPv4, this is 0x0800
    uint8_t  hw_addr_len; // For Ethernet, this is 6
    uint8_t  proto_addr_len; // For IPv4, this is 4
    uint16_t operation; // ARP_OP_REQUEST or ARP_OP_REPLY
    uint8_t  sender_mac[6]; // MAC address of the sender
    uint32_t sender_ip; // IP address of the sender (in network byte order)
    uint8_t  target_mac[6]; // MAC address of the target (ignored in requests, filled in replies)
    uint32_t target_ip; // IP address of the target (in network byte order)
} __attribute__((packed));

void arp_handle_packet(void *payload, uint16_t length);
void arp_send_request(uint32_t target_ip);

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
    uint8_t pending;       // ARP request sent, waiting for reply
    uint32_t timestamp;    // tick count when request was sent
};

// Called from arp_handle_packet whenever we see any ARP packet (request or
// reply) — we learn the sender's IP→MAC mapping for free.
void arp_cache_update(uint32_t ip, const uint8_t *mac);

// Returns a pointer to the 6-byte MAC for the given IP, or NULL on miss.
// The pointer is into the static cache table and is valid until the next
// arp_cache_update call — callers must copy it before yielding.
uint8_t *arp_cache_lookup(uint32_t ip);

void arp_cache_set_pending(uint32_t ip);  

#endif