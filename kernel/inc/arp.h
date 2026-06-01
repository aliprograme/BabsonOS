#ifndef ARP_H
#define ARP_H

#include "stdint.h"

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

void arp_handle_packet(void *payload, uint16_t length);
void arp_send_request(uint32_t target_ip);

// These should be defined in your ARP cache module:
void     arp_cache_update(uint32_t ip, uint8_t mac[6]);
uint8_t *arp_cache_lookup(uint32_t ip);
void     arp_cache_set_pending(uint32_t ip);

#endif