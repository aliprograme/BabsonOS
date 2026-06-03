#include "kping.h"
#include "ethernet.h"
#include "e1000.h"
#include "timer.h"
#include "stdio.h"
#include "kmalloc.h"
#include "util.h"
#include "task.h"

/* Global ping reply queue */
static struct ping_reply ping_queue[MAX_PING_QUEUE];
static int ping_queue_head = 0;
static int ping_queue_tail = 0;
static int ping_queue_count = 0;

/* Simple checksum for ping payload validation */
extern uint16_t internet_checksum(void *addr, int count);

extern uint32_t schedule(uint32_t context);

static void inline sys_yield(void) {
    // Trigger a proper context switch via the syscall interrupt.
    // This ensures that the current registers are saved and the scheduler
    // can switch to a new task stack and address space safely.
    __asm__ volatile("int $0x80" : : "a"(15)); // SYS_YIELD
}
/* Inline helper for yielding CPU */
static inline void ping_yield(void) {
    extern void sys_yield(void);
    sys_yield();
}

void ping_init(void)
{
    memset(ping_queue, 0, sizeof(ping_queue));
    ping_queue_head = 0;
    ping_queue_tail = 0;
    ping_queue_count = 0;
    printf("[PING]: Subsystem initialized (queue size=%d)\n", MAX_PING_QUEUE);
}

/* Called from icmp.c when we receive an ICMP Echo Reply (type 0) */
void ping_handle_reply(struct icmp_packet *icmp, uint16_t icmp_len,
                       struct ip_header *ip_hdr, uint32_t timestamp)
{
    if (icmp_len < sizeof(struct icmp_packet))
        return;

    uint16_t payload_len = icmp_len - sizeof(struct icmp_packet);
    if (payload_len > PING_PAYLOAD_MAX)
        payload_len = PING_PAYLOAD_MAX;

    /* Find a free slot or overwrite oldest */
    int slot = -1;

    /* Try to find existing slot with same id to replace */
    for (int i = 0; i < MAX_PING_QUEUE; i++) {
        if (ping_queue[i].valid && ping_queue[i].id == icmp->id) {
            slot = i;
            break;
        }
    }

    /* Or find first free slot */
    if (slot == -1) {
        for (int i = 0; i < MAX_PING_QUEUE; i++) {
            if (!ping_queue[i].valid) {
                slot = i;
                break;
            }
        }
    }

    /* Or overwrite oldest (circular) */
    if (slot == -1) {
        slot = ping_queue_tail;
        ping_queue_tail = (ping_queue_tail + 1) % MAX_PING_QUEUE;
    }

    ping_queue[slot].src_ip = ip_hdr->src_ip;
    ping_queue[slot].id = ntohs(icmp->id);
    ping_queue[slot].sequence = ntohs(icmp->sequence);
    ping_queue[slot].timestamp = timestamp;
    ping_queue[slot].payload_len = payload_len;
    ping_queue[slot].valid = 1;

    uint8_t *icmp_payload = (uint8_t *)icmp + sizeof(struct icmp_packet);
    for (uint16_t i = 0; i < payload_len; i++)
        ping_queue[slot].payload[i] = icmp_payload[i];

    // printf("[PING]: Reply queued from 0x%x id=%d seq=%d payload=%d bytes\n",
    //        ip_hdr->src_ip, ping_queue[slot].id, ping_queue[slot].sequence, payload_len);
}

/* Send ICMP Echo Request */
int ping_send_request(uint32_t dst_ip, uint16_t id, uint16_t sequence,
                      const void *payload, uint16_t payload_len)
{
    if (payload_len > PING_PAYLOAD_MAX)
        payload_len = PING_PAYLOAD_MAX;

    uint16_t icmp_total = sizeof(struct icmp_packet) + payload_len;
    uint8_t *icmp_buf = (uint8_t *)kmalloc(icmp_total);
    if (!icmp_buf)
        return -1;

    struct icmp_packet *icmp = (struct icmp_packet *)icmp_buf;
    icmp->type = 8;     /* Echo Request */
    icmp->code = 0;
    icmp->checksum = 0;
    icmp->id = htons(id);
    icmp->sequence = htons(sequence);

    /* Copy payload after ICMP header */
    uint8_t *dst_payload = icmp_buf + sizeof(struct icmp_packet);
    const uint8_t *src_payload = (const uint8_t *)payload;
    for (uint16_t i = 0; i < payload_len; i++)
        dst_payload[i] = src_payload[i];

    /* Compute checksum over ICMP header + payload */
    icmp->checksum = internet_checksum(icmp, icmp_total);

    // printf("[PING TX]: dst=0x%x id=%d seq=%d len=%d\n", 
    //        dst_ip, id, sequence, icmp_total);

    int ret = -1;
    int retries = 3;
    while (retries-- > 0) {
        ret = ip_send_packet(dst_ip, PROTO_ICMP, icmp, icmp_total);
        if (ret == -2) {
            /* ARP pending - wait a bit and retry */
            uint32_t wait_start = getTicks();
            while (getTicks() - wait_start < 50) {
                ping_yield();
            }
            continue;
        }
        break;
    }

    kfree(icmp_buf);
    return ret;
}

/* Poll for reply (non-blocking) */
int ping_poll_reply(uint16_t id)
{
    for (int i = 0; i < MAX_PING_QUEUE; i++) {
        if (ping_queue[i].valid && ping_queue[i].id == id)
            return 1;
    }
    return 0;
}

/* Receive reply with timeout (blocking) */
int ping_recv_reply(uint16_t id, uint16_t sequence, struct ping_reply *out,
                    uint32_t timeout_ms)
{
    /* Mark sequence as used to avoid compiler warning */
    (void)sequence;

    if (!out)
        return -1;

    uint32_t start_ticks = getTicks();
    uint32_t timeout_ticks = timeout_ms / 10;  /* Assuming 10ms per tick */
    if (timeout_ticks == 0) timeout_ticks = 1;

    while (1) {
        /* Scan queue for matching reply */
        for (int i = 0; i < MAX_PING_QUEUE; i++) {
            if (ping_queue[i].valid && ping_queue[i].id == id) {
                /* Copy out */
                out->src_ip = ping_queue[i].src_ip;
                out->id = ping_queue[i].id;
                out->sequence = ping_queue[i].sequence;
                out->timestamp = ping_queue[i].timestamp;
                out->payload_len = ping_queue[i].payload_len;
                for (uint16_t j = 0; j < ping_queue[i].payload_len; j++)
                    out->payload[j] = ping_queue[i].payload[j];
                out->valid = 1;

                /* Invalidate queue entry */
                ping_queue[i].valid = 0;

                return 0;  /* Success */
            }
        }

        /* Check timeout */
        if ((getTicks() - start_ticks) >= timeout_ticks)
            return -1;  /* Timeout */

        /* Yield to let network stack process packets */
        ping_yield();
    }
}
