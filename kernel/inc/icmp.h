#ifndef ICMP_H
#define ICMP_H

#include "stdint.h"
#include "ipv4.h"       // for struct ip_header

// #define PROTO_ICMP     1
// struct ip_header;

struct icmp_packet {
    uint8_t  type;
    uint8_t  code;
    uint16_t checksum;
    uint16_t id;
    uint16_t sequence;
} __attribute__((packed));

void icmp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);

#endif