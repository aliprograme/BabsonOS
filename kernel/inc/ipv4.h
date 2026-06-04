#ifndef IPV4_H
#define IPV4_H

#include "stdint.h"

#define PROTO_ICMP 1
#define PROTO_UDP  17
#define PROTO_TCP  6

struct ip_header {
    uint8_t  version_ihl; // Version (4 bits) + Internet Header Length (4 bits, in 32-bit words)
    uint8_t  type_of_service; // Type of Service (not used in this driver, set to 0)
    uint16_t total_length; // Total length of the IP packet (header + payload) in bytes
    uint16_t identification; // Identification (used for fragmentation, set to 0 in this driver)
    uint16_t flags_fragment; // Flags (3 bits) + Fragment Offset (13 bits), set to 0 in this driver since we don't support fragmentation
    uint8_t  time_to_live; // Time to Live (decremented by each router, set to 64 in this driver)
    uint8_t  protocol; // Protocol (e.g., 1 for ICMP, 6 for TCP, 17 for UDP)
    uint16_t header_checksum; // Header checksum (computed over the IP header, set to 0 before calculation)
    uint32_t src_ip; // Source IP address
    uint32_t dest_ip; // Destination IP address
} __attribute__((packed));

void ip_handle_packet(void *payload, uint16_t length);
int  ip_send_packet(uint32_t dst_ip, uint8_t protocol,
                    const void *packet_payload, uint16_t payload_len);

#endif