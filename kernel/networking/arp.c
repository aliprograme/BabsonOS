#include "arp.h"
#include "ethernet.h"
#include "e1000.h"      // for mac_address, e1000_send_packet, KERNEL_STATIC_IP
#include "stdint.h"
#include "stdio.h"

// =============================================================================
// ARP CACHE
// =============================================================================

struct arp_cache_entry arp_cache[ARP_CACHE_SIZE];

void arp_cache_update(uint32_t ip, const uint8_t *mac)
{
    // printf("[ARP CACHE]: update requested for 0x%x\n", ip);
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == ip) {
            // printf("[ARP CACHE]: found existing entry at slot %d, clearing pending\n", i);
            for (int j = 0; j < 6; j++)
                arp_cache[i].mac[j] = mac[j];
            arp_cache[i].pending = 0;
            arp_cache[i].timestamp = 0;
            return;
        }
    }

    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (!arp_cache[i].valid) {
            // printf("[ARP CACHE]: adding new entry to slot %d\n", i);
            arp_cache[i].ip = ip;
            arp_cache[i].valid = 1;
            arp_cache[i].pending = 0;
            arp_cache[i].timestamp = 0;
            for (int j = 0; j < 6; j++)
                arp_cache[i].mac[j] = mac[j];
            // printf("[ARP CACHE]: learned  ip=%u.%u.%u.%u (0x%x)  mac=%x:%x:%x:%x:%x:%x\n",
            //        ((uint8_t *)&ip)[0], ((uint8_t *)&ip)[1],
            //        ((uint8_t *)&ip)[2], ((uint8_t *)&ip)[3],
            //        ip,
            //        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            return;
        }
    }

    printf("[ARP CACHE]: table full, evicting slot 0\n");
    arp_cache[0].ip = ip;
    arp_cache[0].valid = 1;
    arp_cache[0].pending = 0;
    arp_cache[0].timestamp = 0;
    for (int j = 0; j < 6; j++)
        arp_cache[0].mac[j] = mac[j];
}

void arp_cache_set_pending(uint32_t ip)
{
    // printf("[ARP CACHE]: set_pending for 0x%x\n", ip);
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == ip) {
            // printf("[ARP CACHE]: slot %d already exists, marking pending\n", i);
            arp_cache[i].pending = 1;
            arp_cache[i].timestamp = 0;
            return;
        }
    }

    int slot = -1;
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (!arp_cache[i].valid) { slot = i; break; }
    }
    if (slot == -1) {
        printf("[ARP CACHE]: table full for pending, evicting slot 0\n");
        slot = 0;
    }

    arp_cache[slot].ip = ip;
    arp_cache[slot].valid = 1;
    arp_cache[slot].pending = 1;
    arp_cache[slot].timestamp = 0;
    for (int j = 0; j < 6; j++)
        arp_cache[slot].mac[j] = 0;
    // printf("[ARP CACHE]: slot %d initialized as pending for 0x%x\n", slot, ip);
}

uint8_t *arp_cache_lookup(uint32_t ip)
{
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (!arp_cache[i].valid) continue;
        if (arp_cache[i].ip != ip) continue;

        if (arp_cache[i].pending) {
            arp_cache[i].timestamp++;
            if (arp_cache[i].timestamp > 1000) {
                // printf("[ARP CACHE]: slot %d timed out (pending too long)\n", i);
                arp_cache[i].pending = 0;
                arp_cache[i].valid = 0;
                return NULL;
            }
            return (uint8_t *)-1;  // ARP in progress
        }

        return arp_cache[i].mac;
    }
    return NULL;
}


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
        // uint8_t *ip = (uint8_t *)&arp->sender_ip;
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

    // uint8_t *tip = (uint8_t *)&target_ip;
    // uint32_t local_ip = KERNEL_STATIC_IP;
    // uint8_t *sip = (uint8_t *)&local_ip;

    // printf("[ARP TX]: who-has %u.%u.%u.%u tell %u.%u.%u.%u\n",
    //         tip[0], tip[1], tip[2], tip[3],
    //         sip[0], sip[1], sip[2], sip[3]);
}