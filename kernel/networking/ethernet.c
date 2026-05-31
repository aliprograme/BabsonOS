#include "ethernet.h"
#include "arp.h"
#include "icmp.h"
#include "e1000.h"
#include "ipv4.h"
#include "stdio.h"
#include "util.h"
#include "memory.h"

// =============================================================================
// NETWORK STACK — ETHERNET (L2)
// =============================================================================

void ethernet_handle_packet(void *packet_data, uint16_t length)
{
    if (length < sizeof(struct eth_header))
        return;

    struct eth_header *eth = (struct eth_header *)packet_data;
    uint16_t etype = ntohs(eth->ethertype);
    uint8_t *b = (uint8_t *)packet_data;

    printf("[ETH]: len=%u  ethertype=0x%x\n", length, etype);
    printf("[ETH]: dst=%x:%x:%x:%x:%x:%x"
           "  src=%x:%x:%x:%x:%x:%x\n",
           b[0], b[1], b[2], b[3], b[4], b[5],
           b[6], b[7], b[8], b[9], b[10], b[11]);

    void *payload = (uint8_t *)packet_data + sizeof(struct eth_header);
    uint16_t plen = length - sizeof(struct eth_header);

    if (etype == ETH_TYPE_ARP)
        arp_handle_packet(payload, plen);
    else if (etype == ETH_TYPE_IPV4)
        ip_handle_packet(payload, plen);
    else
        printf("[ETH]: unknown ethertype 0x%04x — dropping\n", etype);
}
