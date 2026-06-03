/*
 * BabsonOS Userland Ping Program
 * 
 * Usage: ping <hostname_or_ip> [-c count] [-i interval] [-s size] [-W timeout]
 * 
 * Examples:
 *   ping 8.8.8.8
 *   ping google.com -c 5
 *   ping 192.168.1.1 -c 10 -i 1000 -s 32
 */

#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

/* ICMP Echo Request/Reply type constants */
#define ICMP_ECHO_REQUEST   8
#define ICMP_ECHO_REPLY     0

/* Default ping parameters */
#define DEFAULT_COUNT       4
#define DEFAULT_INTERVAL    1000    /* milliseconds between pings */
#define DEFAULT_SIZE        32      /* payload bytes */
#define DEFAULT_TIMEOUT     3000    /* milliseconds to wait for reply */
#define MAX_PAYLOAD         56

/* Ping statistics */
struct ping_stats {
    int transmitted;
    int received;
    int lost;
    unsigned int min_rtt;
    unsigned int max_rtt;
    unsigned int total_rtt;
};

/* Parse dotted-decimal IP string to uint32_t (returns host byte order) */
static unsigned int parse_ip(const char *str)
{
    unsigned int ip = 0;
    unsigned int octet = 0;
    int shift = 0;

    for (int i = 0; str[i]; i++) {
        if (str[i] >= '0' && str[i] <= '9') {
            octet = octet * 10 + (str[i] - '0');
        } else if (str[i] == '.') {
            ip |= (octet << shift);
            octet = 0;
            shift += 8;
        } else {
            return 0;  /* Invalid character */
        }
    }
    ip |= (octet << shift);
    return ip;
}

/* Convert uint32_t IP to dotted-decimal string */
static void ip_to_string(unsigned int ip, char *buf)
{
    unsigned char *b = (unsigned char *)&ip;
    sprintf(buf, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
}

/* Fill payload with pattern (ASCII alphabet cycling) */
static void fill_payload(unsigned char *buf, int size)
{
    for (int i = 0; i < size; i++) {
        buf[i] = 'a' + (i % 26);
    }
}

/* Verify reply payload matches sent payload */
static int verify_payload(const unsigned char *sent, const unsigned char *recv,
                          int len)
{
    for (int i = 0; i < len; i++) {
        if (sent[i] != recv[i])
            return 0;
    }
    return 1;
}

/* Print ping statistics */
static void print_stats(const char *target, struct ping_stats *stats,
                        unsigned int total_time_ms)
{
    char buf[64];
    ip_to_string(parse_ip(target), buf);  /* Will show 0.0.0.0 if hostname */

    printf("\n--- %s ping statistics ---\n", target);
    printf("%d packets transmitted, %d received, ", 
           stats->transmitted, stats->received);

    if (stats->lost > 0) {
        printf("%d%% packet loss, ", 
               (stats->lost * 100) / stats->transmitted);
    } else {
        printf("0%% packet loss, ");
    }

    printf("time %dms\n", total_time_ms);

    if (stats->received > 0) {
        printf("rtt min/avg/max = %d/%d/%d ms\n",
               stats->min_rtt,
               stats->total_rtt / stats->received,
               stats->max_rtt);
    }
}

/* Print usage information */
static void print_usage(const char *prog)
{
    printf("Usage: %s <hostname_or_ip> [options]\n", prog);
    printf("Options:\n");
    printf("  -c <count>    Number of packets to send (default: %d)\n", DEFAULT_COUNT);
    printf("  -i <interval> Interval between packets in ms (default: %d)\n", DEFAULT_INTERVAL);
    printf("  -s <size>     Payload size in bytes (default: %d, max: %d)\n", DEFAULT_SIZE, MAX_PAYLOAD);
    printf("  -W <timeout>  Timeout per packet in ms (default: %d)\n", DEFAULT_TIMEOUT);
    printf("  -h            Show this help message\n");
    printf("\nExamples:\n");
    printf("  %s 8.8.8.8\n", prog);
    printf("  %s google.com -c 5\n", prog);
    printf("  %s 192.168.1.1 -c 10 -i 500 -s 48\n", prog);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    /* Parse target */
    const char *target = argv[1];
    unsigned int dst_ip = parse_ip(target);

    /* Default parameters */
    int count = DEFAULT_COUNT;
    int interval = DEFAULT_INTERVAL;
    int size = DEFAULT_SIZE;
    int timeout = DEFAULT_TIMEOUT;

    /* Parse command line options */
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            count = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            interval = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            size = atoi(argv[i + 1]);
            if (size > MAX_PAYLOAD) size = MAX_PAYLOAD;
            if (size < 0) size = 0;
            i++;
        } else if (strcmp(argv[i], "-W") == 0 && i + 1 < argc) {
            timeout = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            printf("Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    /* If target is not a dotted-decimal IP, try DNS resolution */
    char resolved_name[256];
    if (dst_ip == 0) {
        printf("Resolving %s... ", target);
        unsigned int resolved_ip = 0;
        int dns_ret = sys_dns_resolve(target, &resolved_ip);
        if (dns_ret != 0 || resolved_ip == 0) {
            printf("FAILED\n");
            printf("ping: cannot resolve %s: Unknown host\n", target);
            return 1;
        }
        dst_ip = resolved_ip;
        ip_to_string(dst_ip, resolved_name);
        printf("%s\n", resolved_name);
    } else {
        strcpy(resolved_name, target);
    }

    /* Print ping header */
    printf("PING %s (%s) %d(%d) bytes of data.\n", 
           target, resolved_name, size, size + 28);  /* +28 = IP(20) + ICMP(8) hdr */

    /* Prepare payload buffer */
    unsigned char payload[MAX_PAYLOAD];
    fill_payload(payload, size);

    /* Statistics */
    struct ping_stats stats;
    memset(&stats, 0, sizeof(stats));
    stats.min_rtt = 0xFFFFFFFF;

    unsigned int start_time = 0;  /* We don't have a real time() function, */
    unsigned int end_time = 0;    /* so we'll use tick counts from ping_reply */

    /* Use process ID as ICMP identifier */
    unsigned short ping_id = (unsigned short)sys_find_pid(0);  /* 0 gets current PID */
    if (ping_id == 0) ping_id = 1;

    /* Main ping loop */
    for (int seq = 1; seq <= count; seq++) {
        struct ping_reply reply;
        memset(&reply, 0, sizeof(reply));

        /* Record approximate start time (using uptime ticks) */
        unsigned int send_time = 0;  /* Will be filled from reply timestamp */

        /* Send ICMP Echo Request */
        int send_ret = sys_ping_send(dst_ip, ping_id, seq, 
                                     size > 0 ? payload : NULL, size);
        if (send_ret < 0) {
            if (send_ret != -2) {
                printf("ping: send failed (error %d)\n", send_ret);
            }
            stats.lost++;
            stats.transmitted++;
            continue;
        }

        stats.transmitted++;

        /* Wait for reply */
        int recv_ret = sys_ping_recv(ping_id, seq, &reply, timeout);

        if (recv_ret == 0 && reply.valid) {
            /* Calculate RTT */
            unsigned int rtt = 0;  /* In a real implementation, we'd track send time */
            /* For now, just mark as received */

            stats.received++;

            /* Verify payload if present */
            int payload_ok = 1;
            if (reply.payload_len > 0 && reply.payload_len <= size) {
                payload_ok = verify_payload(payload, reply.payload, reply.payload_len);
            }

            /* Print success line */
            char src_ip_str[64];
            ip_to_string(reply.src_ip, src_ip_str);

            printf("%d bytes from %s: icmp_seq=%d ttl=64 time=~%d ms%s\n",
                   reply.payload_len + 8,  /* ICMP header + payload */
                   src_ip_str,
                   reply.sequence,
                   rtt,  /* Placeholder - real RTT needs kernel timestamp diff */
                   payload_ok ? "" : " (BAD PAYLOAD!)");

            /* Update RTT stats (using placeholder for now) */
            if (rtt < stats.min_rtt) stats.min_rtt = rtt;
            if (rtt > stats.max_rtt) stats.max_rtt = rtt;
            stats.total_rtt += rtt;

        } else {
            /* Timeout or error */
            printf("Request timeout for icmp_seq=%d\n", seq);
            stats.lost++;
        }

        /* Wait interval before next ping (except after last) */
        if (seq < count && interval > 0) {
            /* Simple delay using yield loop - in a real OS you'd use sys_nanosleep */
            for (volatile int delay = 0; delay < interval * 1000; delay++);
        }
    }

    /* Print final statistics */
    print_stats(target, &stats, 0);  /* total_time placeholder */

    /* Return 0 if all received, 1 if some lost, 2 if all lost */
    if (stats.received == 0) return 2;
    if (stats.received < stats.transmitted) return 1;
    return 0;
}
