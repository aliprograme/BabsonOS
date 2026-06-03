#include "arp.h"
#include "ethernet.h"
#include "e1000.h"      // for mac_address, e1000_send_packet, KERNEL_STATIC_IP
#include "stdint.h"
#include "stdio.h"

void arp_handle_packet(void *payload, uint16_t length)
{
    if (length < sizeof(struct arp_packet))
        return;

    struct arp_packet *arp = (struct arp_packet *)payload;

    // printf("[ARP RX]: op=%u sender=0x%x target=0x%x\n", 
    //        ntohs(arp->operation), arp->sender_ip, arp->target_ip);

    if (ntohs(arp->hardware_type) != 1)
        return;
    if (ntohs(arp->protocol_type) != ETH_TYPE_IPV4)
        return;

    arp_cache_update(arp->sender_ip, arp->sender_mac);

    if (ntohs(arp->operation) == ARP_OP_REPLY)
    {
        uint8_t *ip = (uint8_t *)&arp->sender_ip;
        // printf("[ARP RX]: reply from %u.%u.%u.%u (0x%x)\n",
        //        ip[0], ip[1], ip[2], ip[3], arp->sender_ip);
        return;
    }

    if (ntohs(arp->operation) != ARP_OP_REQUEST)
        return;
    
    if (arp->target_ip != KERNEL_STATIC_IP) {
        // printf("[ARP]: request for 0x%x, ignoring (we are 0x%x)\n", arp->target_ip, KERNEL_STATIC_IP);
        return;
    }

    // printf("[ARP]: request for our IP, sending reply\n");

    uint8_t frame[sizeof(struct eth_header) + sizeof(struct arp_packet)];
    struct eth_header *rep_eth = (struct eth_header *)frame;
    struct arp_packet *rep_arp = (struct arp_packet *)(frame + sizeof(struct eth_header));

    for (int i = 0; i < 6; i++)
    {
        rep_eth->dest_mac[i] = arp->sender_mac[i];
        rep_eth->src_mac[i] = mac_address[i];
    }
    rep_eth->ethertype = htons(ETH_TYPE_ARP);

    rep_arp->hardware_type = htons(1);
    rep_arp->protocol_type = htons(ETH_TYPE_IPV4);
    rep_arp->hw_addr_len = 6;
    rep_arp->proto_addr_len = 4;
    rep_arp->operation = htons(ARP_OP_REPLY);
    for (int i = 0; i < 6; i++)
    {
        rep_arp->sender_mac[i] = mac_address[i];
        rep_arp->target_mac[i] = arp->sender_mac[i];
    }
    rep_arp->sender_ip = KERNEL_STATIC_IP;
    rep_arp->target_ip = arp->sender_ip;

    e1000_send_packet(frame, sizeof(frame));
}

void arp_send_request(uint32_t target_ip)
{
    uint8_t frame[sizeof(struct eth_header) + sizeof(struct arp_packet)];
    struct eth_header *eth = (struct eth_header *)frame;
    struct arp_packet *arp = (struct arp_packet *)(frame + sizeof(struct eth_header));

    for (int i = 0; i < 6; i++)
    {
        eth->dest_mac[i] = 0xFF;
        eth->src_mac[i] = mac_address[i];
    }
    eth->ethertype = htons(ETH_TYPE_ARP);

    arp->hardware_type = htons(1);
    arp->protocol_type = htons(ETH_TYPE_IPV4);
    arp->hw_addr_len = 6;
    arp->proto_addr_len = 4;
    arp->operation = htons(ARP_OP_REQUEST);

    for (int i = 0; i < 6; i++)
    {
        arp->sender_mac[i] = mac_address[i];
        arp->target_mac[i] = 0x00;
    }

    arp->sender_ip = KERNEL_STATIC_IP;
    arp->target_ip = target_ip;

    e1000_send_packet(frame, sizeof(frame));

    uint8_t *tip = (uint8_t *)&target_ip;
    uint32_t local_ip = KERNEL_STATIC_IP;
    uint8_t *sip = (uint8_t *)&local_ip;

            // printf("[ARP TX]: who-has %u.%u.%u.%u tell %u.%u.%u.%u\n",
            //        tip[0], tip[1], tip[2], tip[3],
            //        sip[0], sip[1], sip[2], sip[3]);
}