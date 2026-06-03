#ifndef KPING_H
#define KPING_H

#include "stdint.h"
#include "ipv4.h"
#include "icmp.h"       /* Required for struct icmp_packet */

#define MAX_PING_QUEUE      8
#define PING_PAYLOAD_MAX    56
#define PING_TIMEOUT_MS     3000

/* Kernel ping packet structure for queueing replies */
struct ping_reply {
    uint32_t    src_ip;         /* Source IP of the reply */
    uint16_t    id;             /* ICMP identifier */
    uint16_t    sequence;       /* ICMP sequence number */
    uint32_t    timestamp;      /* Kernel tick when received */
    uint16_t    payload_len;    /* Length of payload data */
    uint8_t     payload[PING_PAYLOAD_MAX]; /* Echo reply payload */
    int         valid;          /* Entry is valid */
};

/* Initialize ping subsystem */
void ping_init(void);

/* Called by icmp.c when echo reply (type 0) is received */
void ping_handle_reply(struct icmp_packet *icmp, uint16_t icmp_len, 
                       struct ip_header *ip_hdr, uint32_t timestamp);

/* Kernel API: send ICMP echo request */
int ping_send_request(uint32_t dst_ip, uint16_t id, uint16_t sequence,
                      const void *payload, uint16_t payload_len);

/* Kernel API: receive ICMP echo reply (blocking with timeout) */
int ping_recv_reply(uint16_t id, uint16_t sequence, struct ping_reply *out,
                    uint32_t timeout_ms);

/* Check if any reply exists for given id (non-blocking) */
int ping_poll_reply(uint16_t id);

#endif
