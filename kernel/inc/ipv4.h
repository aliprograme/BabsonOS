#ifndef IPV4_H
#define IPV4_H

#include "stdint.h"

#define PROTO_ICMP 1
#define PROTO_UDP  17
#define PROTO_TCP  6

struct ip_header {
    uint8_t  version_ihl;
    uint8_t  type_of_service;
    uint16_t total_length;
    uint16_t identification;
    uint16_t flags_fragment;
    uint8_t  time_to_live;
    uint8_t  protocol;
    uint16_t header_checksum;
    uint32_t src_ip;
    uint32_t dest_ip;
} __attribute__((packed));

void ip_handle_packet(void *payload, uint16_t length);
int  ip_send_packet(uint32_t dst_ip, uint8_t protocol,
                    const void *packet_payload, uint16_t payload_len);

#endif