#include "dns.h"
#include "udp.h"
#include "e1000.h"
#include "task.h"
#include "stdio.h"
#include "util.h"
#include "ethernet.h"
#include "ipv4.h"
#include "timer.h"
#include "kmalloc.h"

// =============================================================================
// DNS CACHE
// =============================================================================

static struct dns_cache_entry dns_cache[DNS_CACHE_SIZE];

// =============================================================================
// INTERNAL HELPERS
// =============================================================================

// Declare your task scheduler's native transition point at the top of the file
extern uint32_t schedule(uint32_t context);

static void inline sys_yield(void) {
    // Trigger a proper context switch via the syscall interrupt.
    // This ensures that the current registers are saved and the scheduler
    // can switch to a new task stack and address space safely.
    __asm__ volatile("int $0x80" : : "a"(15)); // SYS_YIELD
}
// =============================================================================
// IN-FLIGHT QUERY STATE
//
// Only one DNS query is in flight at a time.  This is fine for a single-tasking
// shell — the calling process blocks (yields) until the response arrives.
// =============================================================================

static uint16_t dns_next_id  = 0xBEEF;  // transaction ID counter
static volatile uint32_t dns_result   = 0;        // filled by dns_udp_handler on success
static volatile int      dns_received = 0;        // flag: response has arrived
static volatile uint16_t dns_expected_id = 0;     // expected transaction ID

// =============================================================================
// NAME ENCODING
//
// DNS encodes hostnames as a sequence of length-prefixed labels.
// "example.com" becomes: \x07 example \x03 com \x00
//
// Returns the number of bytes written into buf.
// =============================================================================

static int dns_encode_name(const char *hostname, uint8_t *buf)
{
    int pos    = 0;
    int start  = 0;
    int len    = strlen(hostname);

    for (int i = 0; i <= len; i++) {
        if (hostname[i] == '.' || hostname[i] == '\0') {
            int label_len = i - start;
            buf[pos++] = (uint8_t)label_len;
            for (int j = 0; j < label_len; j++)
                buf[pos++] = (uint8_t)hostname[start + j];
            start = i + 1;
        }
    }
    buf[pos++] = 0;   // root label terminator
    return pos;
}

// =============================================================================
// NAME DECODING
//
// DNS names in response packets may use pointer compression (RFC 1035 §4.1.4).
// A pointer is a two-byte value with the top two bits set (0xC0xx).
// We follow pointers but track depth to prevent infinite loops.
//
// Writes the decoded name into out (null-terminated).
// Returns the number of bytes consumed from buf at the starting position
// (NOT counting bytes jumped to via pointer — caller uses this to advance past
// the name in the response packet).
// =============================================================================

static int dns_decode_name(const uint8_t *packet,int packet_len,int offset,char *out,int out_max)
{
    int  out_pos      = 0;
    int  bytes_used   = 0;   // how many bytes at 'offset' we consumed
    int  jumped       = 0;   // have we followed a pointer?
    int  jump_count   = 0;
    int  pos          = offset;

    while (pos < packet_len) {
        uint8_t c = packet[pos];

        if (c == 0) {
            // End of name
            if (!jumped) bytes_used = pos - offset + 1;
            break;
        }

        if ((c & 0xC0) == 0xC0) {
            // Pointer
            if (pos + 1 >= packet_len) break;
            int ptr = ((c & 0x3F) << 8) | packet[pos + 1];
            
            // Bounds check for the pointer target
            if (ptr >= packet_len) {
                printf("[DNS]: pointer out of bounds (%d >= %d)\n", ptr, packet_len);
                break;
            }

            if (!jumped) bytes_used = pos - offset + 2;
            jumped = 1;
            pos = ptr;
            if (++jump_count > 10) break;   // loop guard
            continue;
        }

        // Label
        int label_len = c;
        pos++;
        if (pos + label_len > packet_len) break;

        if (out_pos > 0 && out_pos < out_max - 1)
            out[out_pos++] = '.';

        for (int i = 0; i < label_len && out_pos < out_max - 1; i++)
            out[out_pos++] = (char)packet[pos + i];

        pos += label_len;
    }

    if (out_pos < out_max)
        out[out_pos] = '\0';

    return bytes_used;
}

// =============================================================================
// BUILD DNS QUERY PACKET
//
// Constructs a standard recursive A record query for hostname into buf.
// Returns the total packet length.
// =============================================================================

static int dns_build_query(uint16_t txid, const char *hostname,
                            uint8_t    *buf,
                            int         buf_max)
{
    if (buf_max < 512) return -1;

    int pos = 0;

    // Header
    struct dns_header *hdr = (struct dns_header *)buf;
    hdr->id      = htons(txid);
    hdr->flags   = htons(DNS_FLAG_RD);   // recursion desired
    hdr->qdcount = htons(1);
    hdr->ancount = 0;
    hdr->nscount = 0;
    hdr->arcount = 0;
    pos += sizeof(struct dns_header);

    // QNAME
    pos += dns_encode_name(hostname, buf + pos);

    // QTYPE + QCLASS
    struct dns_question_fixed *q = (struct dns_question_fixed *)(buf + pos);
    q->qtype  = htons(DNS_TYPE_A);
    q->qclass = htons(DNS_CLASS_IN);
    pos += sizeof(struct dns_question_fixed);

    return pos;
}

// =============================================================================
// PARSE DNS RESPONSE
//
// Walks the answer section of a DNS response and extracts the first A record.
// Returns the IPv4 address in wire byte order, or 0 on failure.
// =============================================================================

static void dns_hex_dump(const uint8_t *data, int len)
{
    printf("[DNS HEX]: ");
    for (int i = 0; i < len; i++) {
        printf("%x ", data[i]);
        if (i > 0 && (i+1) % 16 == 0) printf("\n[DNS HEX]: ");
    }
    printf("\n");
}

static uint32_t dns_parse_response(const uint8_t *packet, int len)
{
    if (len < (int)sizeof(struct dns_header)) {
        printf("[DNS]: packet too short for header\n");
        return 0;
    }

    const struct dns_header *hdr = (const struct dns_header *)packet;
    uint16_t flags = ntohs(hdr->flags);
    uint16_t id = ntohs(hdr->id);

    // printf("[DNS]: parsing response id=0x%x flags=0x%x\n", id, flags);

    // Must be a response (QR=1)
    if (!(flags & DNS_FLAG_QR)) {
        printf("[DNS]: received a query, not a response\n");
        return 0;
    }

    // Check RCODE (bottom 4 bits of flags)
    int rcode = flags & 0x000F;
    if (rcode != 0) {
        printf("[DNS]: server returned error rcode=%d\n", rcode);
        return 0;
    }

    uint16_t ancount = ntohs(hdr->ancount);
    uint16_t qdcount = ntohs(hdr->qdcount);

    // printf("[DNS]: qdcount=%u ancount=%u\n", qdcount, ancount);

    if (ancount == 0) {
        printf("[DNS]: no answers in response\n");
        return 0;
    }

    int pos = sizeof(struct dns_header);

    // Skip question section
    for (int q = 0; q < qdcount; q++) {
        char dummy[DNS_MAX_HOSTNAME + 1];
        int consumed = dns_decode_name(packet, len, pos, dummy, sizeof(dummy));
        if (consumed <= 0) {
            printf("[DNS]: failed to decode question name\n");
            return 0;
        }
        pos += consumed;
        pos += sizeof(struct dns_question_fixed);
        if (pos > len) return 0;
    }

    // Walk answer records
    for (int a = 0; a < ancount; a++) {
        if (pos >= len) break;

        char name[DNS_MAX_HOSTNAME + 1];
        int consumed = dns_decode_name(packet, len, pos, name, sizeof(name));
        if (consumed <= 0) {
            printf("[DNS]: failed to decode answer name at pos %d\n", pos);
            break;
        }
        pos += consumed;

        if (pos + (int)sizeof(struct dns_rr_fixed) > len) {
            printf("[DNS]: packet truncated in RR fixed fields\n");
            break;
        }

        struct dns_rr_fixed *rr = (struct dns_rr_fixed *)(packet + pos);
        uint16_t rtype    = ntohs(rr->type);
        uint16_t rdlength = ntohs(rr->rdlength);
        pos += sizeof(struct dns_rr_fixed);

        // printf("[DNS]: answer %d: type=%u len=%u\n", a, rtype, rdlength);

        if (rtype == DNS_TYPE_A && rdlength == 4) {
            if (pos + 4 > len) {
                printf("[DNS]: packet truncated in A record data\n");
                break;
            }

            uint32_t ip;
            uint8_t *raw = (uint8_t *)(packet + pos);
            ip = (uint32_t)raw[0]        |
                 ((uint32_t)raw[1] << 8)  |
                 ((uint32_t)raw[2] << 16) |
                 ((uint32_t)raw[3] << 24);

            // printf("[DNS]: resolved %s → %d.%d.%d.%d\n",
            //        name, raw[0], raw[1], raw[2], raw[3]);
            return ip;
        }

        pos += rdlength;
    }

    printf("[DNS]: no A record in response after parsing %u answers\n", ancount);
    return 0;
}

void dns_udp_handler(uint8_t  *data,
                     uint16_t  len,
                     uint16_t  src_port,
                     uint32_t  src_ip)
{
    (void)src_port;
    (void)src_ip;

    if (len < sizeof(struct dns_header)) return;
    struct dns_header *hdr = (struct dns_header *)data;
    uint16_t id = ntohs(hdr->id);

    // printf("[DNS]: received UDP packet len=%u from 0x%x id=0x%x (expected=0x%x)\n", 
    //        len, src_ip, id, dns_expected_id);

    if (id != dns_expected_id) {
        printf("[DNS]: ignoring response with mismatched txid (got 0x%x, expected 0x%x)\n", id, dns_expected_id);
        return;
    }

    // printf("[DNS]: received response (%u bytes) from %d.%d.%d.%d\n", 
    //        len, ((uint8_t*)&src_ip)[0], ((uint8_t*)&src_ip)[1], 
    //        ((uint8_t*)&src_ip)[2], ((uint8_t*)&src_ip)[3]);
    
    // dns_hex_dump(data, len);

    dns_result   = dns_parse_response(data, (int)len);
    dns_received = 1;
}

// =============================================================================
// PUBLIC API — INIT
// =============================================================================

void dns_init(void)
{
    for (int i = 0; i < DNS_CACHE_SIZE; i++) {
        dns_cache[i].ip          = 0;
        dns_cache[i].hostname[0] = '\0';
    }

    // Register our UDP handler so incoming DNS replies are routed here.
    udp_bind(DNS_LOCAL_PORT, dns_udp_handler);

    printf("[DNS]: initialized  server=8.8.8.8  local_port=%d\n",
           DNS_LOCAL_PORT);
}

// =============================================================================
// PUBLIC API — RESOLVE
// =============================================================================

uint32_t dns_resolve(const char *hostname)
{
    if (!hostname || hostname[0] == '\0')
        return 0;

    // 1. Check cache first.
    for (int i = 0; i < DNS_CACHE_SIZE; i++) {
        // printf("DEBUG DNS %s \n",dns_cache[i].hostname);
        if (dns_cache[i].ip != 0 &&
            strcmp(dns_cache[i].hostname, hostname) == 0)
        {
            // printf("[DNS]: cache hit for %s → 0x%x\n",
            //        hostname, dns_cache[i].ip);
            return dns_cache[i].ip;
        }
    }

    // 2. Build and send the query.
    uint8_t *query_buf = (uint8_t *)kmalloc(512);
    if (!query_buf) return 0;

    uint16_t txid = dns_next_id++;

    int query_len = dns_build_query(txid, hostname, query_buf, 512);
    if (query_len < 0) {
        printf("[DNS]: failed to build query\n");
        kfree(query_buf);
        return 0;
    }

    printf("[DNS]: querying 8.8.8.8 for %s (txid=0x%x)\n", hostname, txid);

    // Reset response state before sending.
    dns_result      = 0;
    dns_received    = 0;
    dns_expected_id = txid;

    int retries = 3;
    int ret = -1;

    while (retries-- > 0) {
        ret = udp_send(DNS_SERVER_IP,
                       DNS_LOCAL_PORT,
                       DNS_SERVER_PORT,
                       query_buf,
                       (uint16_t)query_len);

        // Check if your updated IP/ARP layer returned the "ARP in progress" status (-2)
        if (ret == -2) {
            printf("[DNS]: Cold ARP cache slot. Waiting for link-layer resolution...\n");
            
            // Wait for up to 50 ticks (0.5 seconds) for ARP resolution
            uint64_t start_arp = getTicks();
            while (getTicks() - start_arp < 50) {
                sys_yield();
            }
            
            // Loop back and try to transmit the UDP frame again now that the cache is warm
            continue; 
        }
        
        // If it's a structural error (like a packet size validation issue), break out immediately
        if (ret < 0) {
            break;
        }

        // Transmission successful! Break out of the retry wrapper.
        break;
    }

    kfree(query_buf);

    if (ret < 0) {
        printf("[DNS]: udp_send failed permanently (%d) — is 8.8.8.8 reachable?\n", ret);
        return 0;
    }

    // 3. Yield until the response arrives or we time out.
    uint64_t start_wait = getTicks();
    while (!dns_received && (getTicks() - start_wait) < DNS_TIMEOUT_TICKS)
        sys_yield();

    if (!dns_received) {
        printf("[DNS]: timeout waiting for response after %d ticks\n", DNS_TIMEOUT_TICKS);
        return 0;
    }

    if (dns_result == 0) {
        printf("[DNS]: resolution failed for %s\n", hostname);
        return 0;
    }

    // 4. Store in cache.
    // Find a free slot; if none, evict the first entry.
    int slot = 0;
    for (int i = 0; i < DNS_CACHE_SIZE; i++) {
        if (dns_cache[i].ip == 0) { slot = i; break; }
    }
    strcpy(dns_cache[slot].hostname, hostname);
    dns_cache[slot].ip = dns_result;

    // printf("[DNS]: cached %s → 0x%x\n", hostname, dns_result);
    return dns_result;
}

// =============================================================================
// PUBLIC API — FLUSH CACHE
// =============================================================================

void dns_cache_flush(void)
{
    for (int i = 0; i < DNS_CACHE_SIZE; i++) {
        dns_cache[i].ip          = 0;
        dns_cache[i].hostname[0] = '\0';
    }
    printf("[DNS]: cache flushed\n");
}