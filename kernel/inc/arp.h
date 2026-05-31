#ifndef ARP_H
#define ARP_H

#include "stdint.h"

#define ETH_TYPE_ARP   0x0806
#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY   2

struct arp_packet {
    uint16_t hardware_type;
    uint16_t protocol_type;
    uint8_t  hw_addr_len;
    uint8_t  proto_addr_len;
    uint16_t operation;
    uint8_t  sender_mac[6];
    uint32_t sender_ip;
    uint8_t  target_mac[6];
    uint32_t target_ip;
} __attribute__((packed));


uint8_t *arp_cache_lookup(uint32_t ip);
void arp_handle_packet(void *payload, uint16_t length);

#endif