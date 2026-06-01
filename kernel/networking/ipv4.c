#include "ipv4.h"
#include "ethernet.h"
#include "arp.h"
#include "icmp.h"
#include "e1000.h"      // for mac_address, e1000_send_packet, KERNEL_*, TX_BUFFER_SIZE
#include "stdint.h"
#include "stdio.h"

// Forward declarations for UDP/TCP (or include their headers)
void udp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);
void tcp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);

uint16_t internet_checksum(void *addr, int count);

void ip_handle_packet(void *payload, uint16_t length)
{
    if (length < sizeof(struct ip_header))
        return;

    struct ip_header *ip = (struct ip_header *)payload;

    if (ip->dest_ip != KERNEL_STATIC_IP)
        return;

    uint8_t ihl = (ip->version_ihl & 0x0F) * 4;
    void *next = (uint8_t *)payload + ihl;
    uint16_t next_len = ntohs(ip->total_length) - ihl;

    if (ip->protocol == PROTO_ICMP)
        icmp_handle_packet(next, next_len, ip);
    else if (ip->protocol == PROTO_UDP)
        udp_handle_packet(next, next_len, ip);
    else if (ip->protocol == PROTO_TCP)
        tcp_handle_packet(next, next_len, ip);
    else
        printf("[IP]: unhandled protocol %u\n", ip->protocol);
}

int ip_send_packet(uint32_t dst_ip, uint8_t protocol,
                   const void *packet_payload, uint16_t payload_len)
{
    printf("[IP TX]: dst=0x%x protocol=%u\n", dst_ip, protocol);

    uint8_t *dst_mac = arp_cache_lookup(dst_ip);

    if (dst_mac == (uint8_t *)-1)
    {
        printf("[IP TX]: ARP pending for 0x%x, waiting...\n", dst_ip);
        return -2;
    }

    if (dst_mac != NULL)
    {
        uint16_t ip_total = sizeof(struct ip_header) + payload_len;
        uint16_t frame_size = sizeof(struct eth_header) + ip_total;
        if (frame_size > TX_BUFFER_SIZE)
            return -1;

        uint8_t frame[TX_BUFFER_SIZE];
        struct eth_header *eth = (struct eth_header *)frame;
        struct ip_header *ip = (struct ip_header *)(frame + sizeof(struct eth_header));
        uint8_t *ip_payload = frame + sizeof(struct eth_header) + sizeof(struct ip_header);

        for (int i = 0; i < 6; i++)
        {
            eth->dest_mac[i] = dst_mac[i];
            eth->src_mac[i] = mac_address[i];
        }
        eth->ethertype = htons(ETH_TYPE_IPV4);

        ip->version_ihl = 0x45;
        ip->type_of_service = 0;
        ip->total_length = htons(ip_total);
        ip->identification = 0;
        ip->flags_fragment = 0;
        ip->time_to_live = 64;
        ip->protocol = protocol;
        ip->src_ip = KERNEL_STATIC_IP;
        ip->dest_ip = dst_ip;
        ip->header_checksum = 0;
        ip->header_checksum = internet_checksum(ip, sizeof(struct ip_header));

        const uint8_t *src = (const uint8_t *)packet_payload;
        for (uint16_t i = 0; i < payload_len; i++)
            ip_payload[i] = src[i];

        return e1000_send_packet(frame, frame_size);
    }

    uint32_t arp_target;
    if ((dst_ip & KERNEL_SUBNET_MASK) == (KERNEL_STATIC_IP & KERNEL_SUBNET_MASK))
        arp_target = dst_ip;
    else
        arp_target = KERNEL_DEFAULT_GATEWAY;

    printf("[IP TX]: ARP miss. Resolving %u.%u.%u.%u\n",
           ((uint8_t *)&arp_target)[0],
           ((uint8_t *)&arp_target)[1],
           ((uint8_t *)&arp_target)[2],
           ((uint8_t *)&arp_target)[3]);

    arp_cache_set_pending(arp_target);
    arp_send_request(arp_target);

    return -2;
}