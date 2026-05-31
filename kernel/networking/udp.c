#include "udp.h"
#include "e1000.h"
#include "stdio.h"

// =============================================================================
// ARP CACHE
//
// Populated automatically by arp_handle_packet every time we see a sender's
// IP+MAC pair.  udp_send() consults this table to resolve dst_ip → dst_mac
// before building the Ethernet frame.
//
// Why learn from ARP requests instead of only replies?
//   When the host sends us an ARP request ("who has 192.168.1.50?") it
//   includes its own IP and MAC in the sender fields.  We can learn that
//   mapping for free without sending our own ARP request first.  For a
//   single-host setup this means the cache is warm by the time the first
//   UDP datagram arrives.
// =============================================================================

static struct arp_cache_entry arp_cache[ARP_CACHE_SIZE];

// Update or insert an IP→MAC mapping in the cache.
// If the IP is already present, refresh its MAC.
// If the table is full, overwrite the first slot (simple eviction policy).
void arp_cache_update(uint32_t ip, const uint8_t *mac)
{
    // First pass: look for an existing entry to refresh.
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == ip) {
            for (int j = 0; j < 6; j++)
                arp_cache[i].mac[j] = mac[j];
            printf("[ARP CACHE]: refreshed  ip=0x%x  mac=%x:%x:%x:%x:%x:%x\n",
                   ip, mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
            return;
        }
    }

    // Second pass: find a free slot.
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (!arp_cache[i].valid) {
            arp_cache[i].ip    = ip;
            arp_cache[i].valid = 1;
            for (int j = 0; j < 6; j++)
                arp_cache[i].mac[j] = mac[j];
            printf("[ARP CACHE]: learned  ip=0x%x  mac=%x:%x:%x:%x:%x:%x\n",
                   ip, mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
            return;
        }
    }

    // Table full: overwrite slot 0.
    printf("[ARP CACHE]: table full, evicting slot 0\n");
    arp_cache[0].ip    = ip;
    arp_cache[0].valid = 1;
    for (int j = 0; j < 6; j++)
        arp_cache[0].mac[j] = mac[j];
}

// Return a pointer to the cached MAC for ip, or NULL on miss.
uint8_t *arp_cache_lookup(uint32_t ip)
{
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == ip)
            return arp_cache[i].mac;
    }
    return NULL;
}

// =============================================================================
// UDP SOCKET TABLE
//
// A flat array of (port, handler) pairs.  Linear search is O(UDP_MAX_SOCKETS)
// which is trivially fast for 16 entries.
// =============================================================================

struct udp_socket {
    uint16_t      port;     // host byte order; 0 = slot is free
    udp_handler_t handler;
};

static struct udp_socket udp_sockets[UDP_MAX_SOCKETS];

// =============================================================================
// INTERNAL HELPERS
// =============================================================================

// Print payload bytes as hex — useful for debugging received datagrams.
static void udp_hex_dump(const void *buffer, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)buffer;
    printf("[UDP HEX]: ");
    for (uint16_t i = 0; i < len; i++)
        printf("%x ", p[i]);
    printf("\n");
}

// Byte-copy len bytes from src to dst.
// We avoid memcpy() because in a freestanding kernel environment the C library
// is not available and memcpy may not be linked.
static void udp_memcpy(void *dst, const void *src, uint16_t len)
{
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (uint16_t i = 0; i < len; i++)
        d[i] = s[i];
}

// Compute the RFC 768 UDP checksum.
//
// The checksum covers a 12-byte pseudo-header (never transmitted) followed by
// the real UDP header and payload.  We build the pseudo-header on the stack,
// then run the standard ones-complement sum across both regions.
//
// Passing checksum = 0 to the host is technically valid (RFC 768 §checksum),
// but some modern stacks (Linux with UDP_NO_CHECK6, BSD) will silently drop
// zero-checksum datagrams.  Computing a real checksum is always safer.
static uint16_t udp_checksum(
    uint32_t    src_ip,
    uint32_t    dst_ip,
    const void *udp_hdr,    // points at struct udp_header
    uint16_t    udp_total   // sizeof(udp_header) + data_len, in HOST byte order
)
{
    // Build the pseudo-header in host byte order (internet_checksum works on
    // raw bytes so the byte order in the struct must match the wire layout).
    struct udp_pseudo_header ph;
    ph.src_ip     = src_ip;        // already in wire byte order
    ph.dst_ip     = dst_ip;        // already in wire byte order
    ph.zero       = 0;
    ph.protocol   = PROTO_UDP;     // 17 — single byte, no swap needed
    ph.udp_length = htons(udp_total); // network byte order

    // RFC 1071 ones-complement sum: sum pseudo-header and UDP segment together.
    // We achieve this by running internet_checksum over the pseudo-header first,
    // then continuing the accumulation over the UDP header+data by manually
    // folding the two partial sums.
    //
    // Simpler approach: assemble them contiguously in a scratch buffer.
    // The scratch buffer is at most 12 + 8 + UDP_MAX_PAYLOAD = 2026 bytes.
    // That is too large for the stack, so we fold two separate checksums instead.
    //
    // Ones-complement addition is associative, so:
    //   checksum(A || B) == ones_add(checksum_partial(A), checksum_partial(B))
    //
    // internet_checksum already returns the final complement; we need the
    // partial sums before complementing.  We re-implement the fold here.

    uint32_t sum = 0;

    // Sum pseudo-header
    {
        uint16_t *p = (uint16_t *)&ph;
        int count   = (int)sizeof(ph);
        while (count > 1) { sum += *p++; count -= 2; }
        if (count)         sum += *(uint8_t *)p;
    }

    // Sum UDP header + data
    {
        uint16_t *p = (uint16_t *)udp_hdr;
        int count   = (int)udp_total;
        while (count > 1) { sum += *p++; count -= 2; }
        if (count)         sum += *(uint8_t *)p;
    }

    // Fold carries and complement
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    uint16_t result = (uint16_t)(~sum);

    // RFC 768: a computed checksum of 0 must be transmitted as 0xFFFF so the
    // receiver can distinguish "checksum not computed" (0) from "checksum is
    // all ones" (0xFFFF, which is also a valid non-zero result).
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
    // Reject port 0 — it is reserved and never appears in real traffic.
    if (port == 0) {
        printf("[UDP]: bind refused port 0 is reserved\n");
        return -1;
    }

    // If the port is already bound, replace the handler.
    for (int i = 0; i < UDP_MAX_SOCKETS; i++) {
        if (udp_sockets[i].port == port) {
            udp_sockets[i].handler = handler;
            printf("[UDP]: rebound port %u\n", port);
            return 0;
        }
    }

    // Find a free slot.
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
    uint16_t udp_total = ntohs(udp->length);   // header + data

    // Sanity checks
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

    printf("[UDP RX]: src=%u  dst=%u  data_len=%u\n",
           src_port, dst_port, data_len);

    if (data_len > 0)
        udp_hex_dump(data, data_len);

    // Learn the sender's IP→MAC from the ARP cache so we can reply without
    // sending a separate ARP request.  The MAC lives in the Ethernet header
    // that immediately precedes the IP header in the RX buffer.
    //
    // Layout in the DMA buffer:
    //   [eth_header 14B][ip_header 20B][udp_header 8B][data ...]
    //
    // ip_hdr was passed in from ip_handle_packet which received it as
    // (packet_data + sizeof(eth_header)), so walking back by sizeof(eth_header)
    // lands exactly on the eth_header.
    struct eth_header *eth =
        (struct eth_header *)((uint8_t *)ip_hdr - sizeof(struct eth_header));
    arp_cache_update(ip_hdr->src_ip, eth->src_mac);

    // Dispatch to the registered handler.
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
        printf("[UDP TX]: payload too large (%u > %u)\n",
               data_len, UDP_MAX_PAYLOAD);
        return -1;
    }

    // Resolve dst_ip → dst_mac via ARP cache.
    // If there is a miss the caller must arrange for an ARP request (not yet
    // implemented) or ensure the cache is warm before calling udp_send.
    uint8_t *dst_mac = arp_cache_lookup(dst_ip);
    if (!dst_mac) {
        printf("[UDP TX]: ARP miss for ip=0x%x — cannot send\n", dst_ip);
        return -1;
    }

    // Compute sizes
    uint16_t udp_total   = (uint16_t)sizeof(struct udp_header) + data_len;
    uint16_t ip_total    = (uint16_t)sizeof(struct ip_header)  + udp_total;
    uint16_t frame_total = (uint16_t)sizeof(struct eth_header) + ip_total;

    if (frame_total > TX_BUFFER_SIZE) {
        printf("[UDP TX]: frame too large (%u > %u)\n",
               frame_total, TX_BUFFER_SIZE);
        return -1;
    }

    // Build frame in a local buffer.
    // Layout: [eth_header][ip_header][udp_header][data]
    uint8_t frame[TX_BUFFER_SIZE];

    // Zero the entire frame so padding bytes and unused fields are clean.
    for (int i = 0; i < frame_total; i++)
        frame[i] = 0;

    struct eth_header *eth =
        (struct eth_header *)frame;

    struct ip_header *ip =
        (struct ip_header *)(frame + sizeof(struct eth_header));

    struct udp_header *udp =
        (struct udp_header *)((uint8_t *)ip + sizeof(struct ip_header));

    uint8_t *udp_payload =
        (uint8_t *)udp + sizeof(struct udp_header);

    // --- Copy payload ---
    udp_memcpy(udp_payload, data, data_len);

    // --- Ethernet header ---
    for (int i = 0; i < 6; i++) {
        eth->dest_mac[i] = dst_mac[i];
        eth->src_mac[i]  = mac_address[i];
    }
    eth->ethertype = htons(ETH_TYPE_IPV4);

    // --- IPv4 header ---
    // version=4, IHL=5 (20 bytes, no options)
    ip->version_ihl     = 0x45;
    ip->type_of_service = 0;
    ip->total_length    = htons(ip_total);
    ip->identification  = 0;    // no fragmentation
    ip->flags_fragment  = 0;
    ip->time_to_live    = 64;
    ip->protocol        = PROTO_UDP;
    ip->src_ip          = KERNEL_STATIC_IP;
    ip->dest_ip         = dst_ip;
    ip->header_checksum = 0;    // must be zero before computing
    ip->header_checksum = internet_checksum(ip, sizeof(struct ip_header));

    // --- UDP header ---
    udp->src_port = htons(src_port);
    udp->dst_port = htons(dst_port);
    udp->length   = htons(udp_total);
    udp->checksum = 0;  // must be zero before computing

    // Compute real UDP checksum over pseudo-header + UDP header + data.
    // We pass a pointer to the UDP header (which already contains the payload
    // immediately after it in our frame buffer) so the checksum function sees
    // the complete UDP segment in one contiguous region.
    udp->checksum = udp_checksum(
        KERNEL_STATIC_IP,
        dst_ip,
        udp,
        udp_total
    );

    printf("[UDP TX]: src_port=%u  dst_port=%u  data_len=%u  frame=%u bytes"
           "  checksum=0x%x\n",
           src_port, dst_port, data_len, frame_total, udp->checksum);

    return e1000_send_packet(frame, frame_total);
}

// =============================================================================
// BUILT-IN SERVICES
// =============================================================================

// Echo service: reflect every received datagram back to the sender on the
// same src/dst port pair.
//
// To test from the host:
//   echo "hello babsonOS" | nc -u 192.168.1.50 1234
//   # or for continuous testing:
//   while true; do echo "ping $(date)" | nc -u -w1 192.168.1.50 1234; done
void udp_echo_service(
    uint8_t  *data,
    uint16_t  len,
    uint16_t  src_port,
    uint32_t  src_ip
)
{
    printf("[UDP ECHO]: reflecting %u bytes back to port %u\n", len, src_port);
    udp_send(src_ip, 1234, src_port, data, len);
}