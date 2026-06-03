#include "udp.h"
#include "e1000.h"
#include "stdio.h"
#include "ethernet.h"
#include "ipv4.h"
#include "kmalloc.h"

// =============================================================================
// ARP CACHE
// =============================================================================

static struct arp_cache_entry arp_cache[ARP_CACHE_SIZE];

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

// =============================================================================
// UDP SOCKET TABLE
// =============================================================================

struct udp_socket {
    uint16_t      port;
    udp_handler_t handler;
};

static struct udp_socket udp_sockets[UDP_MAX_SOCKETS];

// =============================================================================
// INTERNAL HELPERS
// =============================================================================

static void udp_hex_dump(const void *buffer, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)buffer;
    printf("[UDP HEX]: ");
    for (uint16_t i = 0; i < len; i++)
        printf("%x ", p[i]);
    printf("\n");
}

static uint16_t udp_checksum(
    uint32_t    src_ip,
    uint32_t    dst_ip,
    const void *udp_hdr,
    uint16_t    udp_total
)
{
    struct udp_pseudo_header ph;
    ph.src_ip     = src_ip;
    ph.dst_ip     = dst_ip;
    ph.zero       = 0;
    ph.protocol   = PROTO_UDP;
    ph.udp_length = htons(udp_total);

    uint32_t sum = 0;

    {
        uint16_t *p = (uint16_t *)&ph;
        int count   = (int)sizeof(ph);
        while (count > 1) { sum += *p++; count -= 2; }
        if (count)         sum += *(uint8_t *)p;
    }

    {
        uint16_t *p = (uint16_t *)udp_hdr;
        int count   = (int)udp_total;
        while (count > 1) { sum += *p++; count -= 2; }
        if (count)         sum += *(uint8_t *)p;
    }

    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    uint16_t result = (uint16_t)(~sum);
    if (result == 0)
        result = 0xFFFF;

    return result;
}

// =============================================================================
// PUBLIC API — INIT
// =============================================================================

void udp_init(void)
{
    for (int i = 0; i < UDP_MAX_SOCKETS; i++) {
        udp_sockets[i].port    = 0;
        udp_sockets[i].handler = 0;
    }

    for (int i = 0; i < ARP_CACHE_SIZE; i++)
        arp_cache[i].valid = 0;

    printf("[UDP]: initialized  (%d socket slots, %d ARP cache slots)\n",
           UDP_MAX_SOCKETS, ARP_CACHE_SIZE);
}

// =============================================================================
// PUBLIC API — BIND / UNBIND
// =============================================================================

int udp_bind(uint16_t port, udp_handler_t handler)
{
    if (port == 0) {
        printf("[UDP]: bind refused port 0 is reserved\n");
        return -1;
    }

    for (int i = 0; i < UDP_MAX_SOCKETS; i++) {
        if (udp_sockets[i].port == port) {
            udp_sockets[i].handler = handler;
            printf("[UDP]: rebound port %u\n", port);
            return 0;
        }
    }

    for (int i = 0; i < UDP_MAX_SOCKETS; i++) {
        if (udp_sockets[i].port == 0) {
            udp_sockets[i].port    = port;
            udp_sockets[i].handler = handler;
            printf("[UDP]: bound port %u to slot %d\n", port, i);
            return 0;
        }
    }

    printf("[UDP]: bind failed socket table full (max %d)\n", UDP_MAX_SOCKETS);
    return -1;
}

void udp_unbind(uint16_t port)
{
    for (int i = 0; i < UDP_MAX_SOCKETS; i++) {
        if (udp_sockets[i].port == port) {
            udp_sockets[i].port    = 0;
            udp_sockets[i].handler = 0;
            printf("[UDP]: unbound port %u\n", port);
            return;
        }
    }
}

// =============================================================================
// PUBLIC API — RECEIVE PATH
// =============================================================================

void udp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr)
{
    if (length < sizeof(struct udp_header)) {
        printf("[UDP]: packet too short (%u bytes)\n", length);
        return;
    }

    struct udp_header *udp = (struct udp_header *)payload;

    uint16_t src_port  = ntohs(udp->src_port);
    uint16_t dst_port  = ntohs(udp->dst_port);
    uint16_t udp_total = ntohs(udp->length);

    if (udp_total < sizeof(struct udp_header)) {
        printf("[UDP]: length field too small (%u)\n", udp_total);
        return;
    }
    if (udp_total > length) {
        printf("[UDP]: length field (%u) exceeds IP payload (%u)\n",
               udp_total, length);
        return;
    }

    uint16_t  data_len = udp_total - (uint16_t)sizeof(struct udp_header);
    uint8_t  *data     = (uint8_t *)payload + sizeof(struct udp_header);

    // printf("[UDP RX]: src=%u  dst=%u  data_len=%u\n",
    //        src_port, dst_port, data_len);

    if (data_len > 0)
        udp_hex_dump(data, data_len);

    struct eth_header *eth =
        (struct eth_header *)((uint8_t *)ip_hdr - sizeof(struct eth_header));
    arp_cache_update(ip_hdr->src_ip, eth->src_mac);

    udp_handler_t handler = NULL;
    for (int i = 0; i < UDP_MAX_SOCKETS; i++) {
        if (udp_sockets[i].port == dst_port) {
            handler = udp_sockets[i].handler;
            break;
        }
    }

    if (handler) {
        handler(data, data_len, src_port, ip_hdr->src_ip);
    } else {
        printf("[UDP]: no handler for port %u — dropping\n", dst_port);
    }
}

// =============================================================================
// PUBLIC API — TRANSMIT PATH
// =============================================================================

int udp_send(
    uint32_t    dst_ip,
    uint16_t    src_port,
    uint16_t    dst_port,
    const void *data,
    uint16_t    data_len
)
{
    if (data_len > UDP_MAX_PAYLOAD) {
        printf("[UDP TX]: payload too large (%u > %u)\n", data_len, UDP_MAX_PAYLOAD);
        return -1;
    }

    uint16_t udp_total = (uint16_t)sizeof(struct udp_header) + data_len;
    uint8_t *udp_packet = (uint8_t *)kmalloc(udp_total);
    if (!udp_packet) return -1;

    struct udp_header *udp = (struct udp_header *)udp_packet;
    uint8_t *udp_payload   = udp_packet + sizeof(struct udp_header);

    for (uint16_t i = 0; i < data_len; i++) {
        udp_payload[i] = ((const uint8_t *)data)[i];
    }

    udp->src_port = htons(src_port);
    udp->dst_port = htons(dst_port);
    udp->length   = htons(udp_total);
    udp->checksum = 0;
    udp->checksum = udp_checksum(KERNEL_STATIC_IP, dst_ip, udp, udp_total);

    int status = ip_send_packet(dst_ip, PROTO_UDP, udp_packet, udp_total);
    kfree(udp_packet);
    return status;
}

// =============================================================================
// BUILT-IN SERVICES
// =============================================================================

void udp_echo_service(
    uint8_t  *data,
    uint16_t  len,
    uint16_t  src_port,
    uint32_t  src_ip
)
{
    // printf("[UDP ECHO]: reflecting %u bytes back to port %u\n", len, src_port);
    udp_send(src_ip, 1234, src_port, data, len);
}