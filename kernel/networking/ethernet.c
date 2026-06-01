#include "ethernet.h"
#include "e1000.h"      // for mac_address (extern)
#include "arp.h"
#include "ipv4.h"
#include "stdint.h"
#include "stdio.h"

void ethernet_handle_packet(void *packet_data, uint16_t length)
{
    if (length < sizeof(struct eth_header))
        return;

    struct eth_header *eth = (struct eth_header *)packet_data;
    uint16_t etype = ntohs(eth->ethertype);

    void *payload = (uint8_t *)packet_data + sizeof(struct eth_header);
    uint16_t plen = length - sizeof(struct eth_header);

    if (etype == ETH_TYPE_ARP)
        arp_handle_packet(payload, plen);
    else if (etype == ETH_TYPE_IPV4)
        ip_handle_packet(payload, plen);
}