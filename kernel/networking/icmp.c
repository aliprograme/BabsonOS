#include "icmp.h"
#include "ethernet.h"
#include "ipv4.h"
#include "e1000.h"      // for mac_address, e1000_send_packet, KERNEL_STATIC_IP, TX_BUFFER_SIZE
#include "stdint.h"
#include "stdio.h"
#include "kping.h"
#include "timer.h"

uint16_t internet_checksum(void *addr, int count);

void icmp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr)
{
    if (length < sizeof(struct icmp_packet))
        return;

    struct icmp_packet *icmp = (struct icmp_packet *)payload;

    /* Handle Echo Request (type 8) - send reply back */
    if (icmp->type == 8) {
        uint16_t ip_total = ntohs(ip_hdr->total_length);
        uint16_t frame_size = sizeof(struct eth_header) + ip_total;

        if (frame_size > TX_BUFFER_SIZE)
            return;

        uint8_t reply[TX_BUFFER_SIZE];
        struct eth_header *rep_eth = (struct eth_header *)reply;
        struct ip_header *rep_ip = (struct ip_header *)(reply + sizeof(struct eth_header));
        struct icmp_packet *rep_icmp = (struct icmp_packet *)((uint8_t *)rep_ip +
                                   ((ip_hdr->version_ihl & 0x0F) * 4));

        uint8_t *s = (uint8_t *)ip_hdr;
        uint8_t *d = (uint8_t *)rep_ip;
        for (uint16_t i = 0; i < ip_total; i++)
            d[i] = s[i];

        struct eth_header *orig_eth = (struct eth_header *)((uint8_t *)ip_hdr - sizeof(struct eth_header));
        for (int i = 0; i < 6; i++)
        {
            rep_eth->dest_mac[i] = orig_eth->src_mac[i];
            rep_eth->src_mac[i] = mac_address[i];
        }
        rep_eth->ethertype = htons(ETH_TYPE_IPV4);

        rep_ip->src_ip = KERNEL_STATIC_IP;
        rep_ip->dest_ip = ip_hdr->src_ip;
        rep_ip->time_to_live = 64;
        rep_ip->header_checksum = 0;
        rep_ip->header_checksum = internet_checksum(rep_ip, (ip_hdr->version_ihl & 0x0F) * 4);

        rep_icmp->type = 0;         // Echo reply
        rep_icmp->code = 0;
        rep_icmp->checksum = 0;
        uint16_t icmp_len = ip_total - (uint16_t)((ip_hdr->version_ihl & 0x0F) * 4);
        rep_icmp->checksum = internet_checksum(rep_icmp, icmp_len);

        e1000_send_packet(reply, frame_size);
        return;
    }

    /* Handle Echo Reply (type 0) - queue for userspace ping */
    if (icmp->type == 0) {
        ping_handle_reply(icmp, length, ip_hdr, getTicks());
        return;
    }

    /* Unhandled ICMP type */
    printf("[ICMP]: Unhandled type=%u code=%u\n", icmp->type, icmp->code);
}
