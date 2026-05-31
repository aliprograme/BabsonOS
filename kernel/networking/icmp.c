#include "icmp.h"
#include "e1000.h"
#include "ipv4.h"
#include "ethernet.h"
#include "stdio.h"
#include "util.h"
#include "memory.h"
// =============================================================================
// NETWORK STACK — ICMP
// =============================================================================

void icmp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr)
{
    if (length < sizeof(struct icmp_packet))
        return;

    struct icmp_packet *icmp = (struct icmp_packet *)payload;
    printf("[ICMP]: type=%u  code=%u  id=%u  seq=%u\n",
           icmp->type, icmp->code, ntohs(icmp->id), ntohs(icmp->sequence));

    if (icmp->type != 8)
        return; // Only Echo Request

    printf("[ICMP]: Echo Request building reply\n");

    uint16_t ip_total = ntohs(ip_hdr->total_length);
    uint16_t frame_size = sizeof(struct eth_header) + ip_total;

    if (frame_size > TX_BUFFER_SIZE)
    {
        printf("[ICMP]: reply too large (%u bytes) dropping\n", frame_size);
        return;
    }

    uint8_t reply[TX_BUFFER_SIZE];
    struct eth_header *rep_eth = (struct eth_header *)reply;
    struct ip_header *rep_ip = (struct ip_header *)(reply + sizeof(struct eth_header));
    struct icmp_packet *rep_icmp = (struct icmp_packet *)((uint8_t *)rep_ip + ((ip_hdr->version_ihl & 0x0F) * 4));

    // Step 1: mirror entire IP payload (header + ICMP + data)
    uint8_t *src = (uint8_t *)ip_hdr;
    uint8_t *dst = (uint8_t *)rep_ip;
    for (uint16_t i = 0; i < ip_total; i++)
        dst[i] = src[i];

    // Step 2: Ethernet header
    struct eth_header *orig_eth =
        (struct eth_header *)((uint8_t *)ip_hdr - sizeof(struct eth_header));
    for (int i = 0; i < 6; i++)
    {
        rep_eth->dest_mac[i] = orig_eth->src_mac[i];
        rep_eth->src_mac[i] = mac_address[i];
    }
    rep_eth->ethertype = htons(ETH_TYPE_IPV4);

    // Step 3: IPv4 fixups
    rep_ip->src_ip = KERNEL_STATIC_IP;
    rep_ip->dest_ip = ip_hdr->src_ip;
    rep_ip->time_to_live = 64;
    rep_ip->header_checksum = 0;
    rep_ip->header_checksum = internet_checksum(rep_ip,
                                                (ip_hdr->version_ihl & 0x0F) * 4);

    // Step 4: ICMP fixups
    rep_icmp->type = 0; // Echo Reply
    rep_icmp->code = 0;
    rep_icmp->checksum = 0;
    uint16_t icmp_len = ip_total - (uint16_t)((ip_hdr->version_ihl & 0x0F) * 4);
    rep_icmp->checksum = internet_checksum(rep_icmp, icmp_len);

    printf("[ICMP]: sending reply  frame_size=%u\n", frame_size);
    int ret = e1000_send_packet(reply, frame_size);
    printf("[ICMP]: send_packet returned %d\n", ret);
}
