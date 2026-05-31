#include "arp.h"
#include "icmp.h"
#include "e1000.h"
#include "ipv4.h"
#include "ethernet.h"
#include "stdio.h"
#include "util.h"
#include "memory.h"


// =============================================================================
// NETWORK STACK — ARP
// =============================================================================
uint8_t fake_mac[6] = {0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x01};

uint8_t *arp_cache_lookup(uint32_t ip)
{
    (void)ip;

    printf("[ARP]: FAKE lookup used (no ARP cache yet)\n");

    return fake_mac;
}

void arp_handle_packet(void *payload, uint16_t length)
{
    if (length < sizeof(struct arp_packet))
        return;

    struct arp_packet *arp = (struct arp_packet *)payload;

    printf("[ARP]: hwtype=%u proto=0x%x op=%u"
           "  sender=%x:%x:%x:%x:%x:%x  target_ip=0x%x\n",
           ntohs(arp->hardware_type), ntohs(arp->protocol_type),
           ntohs(arp->operation),
           arp->sender_mac[0], arp->sender_mac[1], arp->sender_mac[2],
           arp->sender_mac[3], arp->sender_mac[4], arp->sender_mac[5],
           arp->target_ip);
    printf("[ARP]: KERNEL_STATIC_IP=0x%x\n", KERNEL_STATIC_IP);

    if (ntohs(arp->hardware_type) != 1)
        return;
    if (ntohs(arp->protocol_type) != ETH_TYPE_IPV4)
        return;
    if (ntohs(arp->operation) != ARP_OP_REQUEST)
        return;
    if (arp->target_ip != KERNEL_STATIC_IP)
    {
        printf("[ARP]: not for us (target_ip=0x%x)\n", arp->target_ip);
        return;
    }

    printf("[ARP]: Request for our IP — building reply\n");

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

    int ret = e1000_send_packet(frame, sizeof(frame));
    printf("[ARP]: send_packet returned %d\n", ret);
}
