#include "ipv4.h"
#include "e1000.h"
#include "udp.h"
#include "stdio.h"
#include "util.h"

extern void icmp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);
// =============================================================================
// NETWORK STACK — IPv4 (L3)
// =============================================================================

void ip_handle_packet(void *payload, uint16_t length)
{
    if (length < sizeof(struct ip_header))
        return;

    struct ip_header *ip = (struct ip_header *)payload;

    printf("[IP]: src=0x%x  dst=0x%x  KERNEL_STATIC_IP=0x%x  proto=%u\n",
           ip->src_ip, ip->dest_ip, KERNEL_STATIC_IP, ip->protocol);

    if (ip->dest_ip != KERNEL_STATIC_IP)
    {
        printf("[IP]: not for us dropping\n");
        return;
    }

    uint8_t ihl = (ip->version_ihl & 0x0F) * 4;
    void *next_payload = (uint8_t *)payload + ihl;
    uint16_t next_len = ntohs(ip->total_length) - ihl;

    if (ip->protocol == PROTO_ICMP)
    {
        icmp_handle_packet(next_payload, next_len, ip);
    }
    else if (ip->protocol == PROTO_UDP)
    {
        udp_handle_packet(next_payload, next_len, ip);
    }
    else
    {
        printf("[IP]: unhandled protocol %u\n", ip->protocol);
    }
}
