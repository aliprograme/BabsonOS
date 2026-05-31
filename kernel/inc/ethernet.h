#ifndef ETHERNET_H
#define ETHERNET_H

#include "stdint.h"

#define ETH_TYPE_ARP   0x0806
#define ETH_TYPE_IPV4  0x0800

struct eth_header {
    uint8_t  dest_mac[6];
    uint8_t  src_mac[6];
    uint16_t ethertype;
} __attribute__((packed));

void ethernet_handle_packet(void *packet_data, uint16_t length);

#endif