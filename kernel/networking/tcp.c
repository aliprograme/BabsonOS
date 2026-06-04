#include "tcp.h"
#include "e1000.h"
#include "stdio.h"
#include "udp.h"
#include "util.h"
#include "ethernet.h"
#include "ipv4.h"
#include "kmalloc.h"
#include "arp.h"
// =============================================================================
// SOCKET TABLE
// =============================================================================

static struct tcp_socket sockets[TCP_MAX_SOCKETS];

// =============================================================================
// INTERNAL HELPERS
// =============================================================================

static uint32_t isn_counter = 0xABCD1234;

static uint32_t tcp_next_isn(void)
{
    isn_counter += 64000;
    return isn_counter;
}

static uint16_t tcp_data_length(uint16_t ip_total, uint8_t ip_ihl, uint8_t tcp_doff_nibble)
{
    uint16_t tcp_hdr_len = (uint16_t)(tcp_doff_nibble >> 4) * 4;
    uint16_t tcp_total = ip_total - ip_ihl;
    if (tcp_total < tcp_hdr_len)
        return 0;
    return tcp_total - tcp_hdr_len;
}

// =============================================================================
// CHECKSUM
// =============================================================================

static uint16_t tcp_checksum(uint32_t src_ip, uint32_t dst_ip, const void *tcp_seg, uint16_t tcp_total)
{
    struct tcp_pseudo_header ph;
    ph.src_ip = src_ip;
    ph.dst_ip = dst_ip;
    ph.zero = 0;
    ph.protocol = PROTO_TCP;
    ph.tcp_length = htons(tcp_total);

    uint32_t sum = 0;

    {
        const uint16_t *p = (const uint16_t *)&ph;
        int count = (int)sizeof(ph);
        while (count > 1)
        {
            sum += *p++;
            count -= 2;
        }
        if (count)
            sum += *(const uint8_t *)p;
    }
    {
        const uint16_t *p = (const uint16_t *)tcp_seg;
        int count = (int)tcp_total;
        while (count > 1)
        {
            sum += *p++;
            count -= 2;
        }
        if (count)
            sum += *(const uint8_t *)p;
    }

    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    uint16_t result = (uint16_t)(~sum);
    return result ? result : 0xFFFF;
}

// =============================================================================
// LOW-LEVEL TRANSMIT
// =============================================================================

static void tcp_transmit(struct tcp_socket *sock, uint8_t flags, uint32_t seq, uint32_t ack, const void *data, uint16_t data_len, int with_mss)
{
    uint8_t tcp_hdr_len = with_mss ? 24 : 20;
    uint8_t tcp_doff = (uint8_t)((tcp_hdr_len / 4) << 4);
    uint16_t tcp_total = tcp_hdr_len + data_len;

    uint8_t *tcp_buf = (uint8_t *)kmalloc(tcp_total);
    if (!tcp_buf) return;
    memset(tcp_buf, 0, tcp_total);

    struct tcp_header *tcp = (struct tcp_header *)tcp_buf;

    // --- TCP ---
    tcp->src_port = htons(sock->local_port);
    tcp->dst_port = htons(sock->remote_port);
    tcp->seq_num = htonl(seq);
    tcp->ack_num = htonl(ack);
    tcp->data_offset = tcp_doff;
    tcp->flags = flags;
    tcp->window = htons((uint16_t)TCP_WINDOW_SIZE);
    tcp->urgent_ptr = 0;
    tcp->checksum = 0;

    // MSS option in SYN / SYN-ACK
    if (with_mss)
    {
        uint8_t *opt = (uint8_t *)tcp + 20;
        opt[0] = 2;
        opt[1] = 4;
        opt[2] = (TCP_MSS >> 8) & 0xFF;
        opt[3] = TCP_MSS & 0xFF;
    }

    if (data && data_len > 0)
        memcpy((uint8_t *)tcp + tcp_hdr_len, data, data_len);

    tcp->checksum = tcp_checksum(KERNEL_STATIC_IP, sock->remote_ip,
                                 tcp, tcp_total);

    ip_send_packet(sock->remote_ip, PROTO_TCP, tcp_buf, tcp_total);
    kfree(tcp_buf);

    // printf("[TCP TX]: %s seq=%u ack=%u data=%u  %u->%u  dst_ip=0x%x\n",
    //        (flags & TCP_FLAG_SYN) ? (flags & TCP_FLAG_ACK) ? "SYN-ACK" : "SYN" : (flags & TCP_FLAG_FIN) ? (flags & TCP_FLAG_ACK) ? "FIN-ACK" : "FIN"
    //                                                                          : (flags & TCP_FLAG_RST)   ? "RST"
    //                                                                          : (flags & TCP_FLAG_ACK)   ? (data_len > 0) ? "DATA+ACK" : "ACK"
    //                                                                                                     : "???",
    //        seq, ack, data_len,
    //        sock->local_port, sock->remote_port,
    //        sock->remote_ip);
}

// =============================================================================
// SEND RST WITHOUT A SOCKET
// =============================================================================

static void tcp_send_rst(uint32_t dst_ip, uint16_t src_port, uint16_t dst_port, uint32_t seq, uint32_t ack)
{
    struct tcp_socket tmp;
    memset((void *)&tmp, 0, sizeof(tmp));
    tmp.local_port = src_port;
    tmp.remote_port = dst_port;
    tmp.remote_ip = dst_ip;
    tcp_transmit(&tmp, TCP_FLAG_RST | TCP_FLAG_ACK, seq, ack, 0, 0, 0);
}

// =============================================================================
// SOCKET LOOKUP
// =============================================================================

static struct tcp_socket *tcp_find_socket(uint32_t remote_ip, uint16_t remote_port, uint16_t local_port)
{
    for (int i = 0; i < TCP_MAX_SOCKETS; i++)
    {
        struct tcp_socket *s = &sockets[i];
        if (s->state == TCP_CLOSED || s->state == TCP_LISTEN)
            continue;
        if (s->local_port == local_port &&
            s->remote_port == remote_port &&
            s->remote_ip == remote_ip)
            return s;
    }
    return NULL;
}

static struct tcp_socket *tcp_find_listener(uint16_t local_port)
{
    for (int i = 0; i < TCP_MAX_SOCKETS; i++)
    {
        if (sockets[i].state == TCP_LISTEN &&
            sockets[i].local_port == local_port)
            return &sockets[i];
    }
    return NULL;
}

static struct tcp_socket *tcp_alloc_socket(void)
{
    for (int i = 0; i < TCP_MAX_SOCKETS; i++)
    {
        if (sockets[i].state == TCP_CLOSED)
            return &sockets[i];
    }
    return NULL;
}

static int tcp_socket_id(const struct tcp_socket *s)
{
    return (int)(s - sockets);
}

// =============================================================================
// PUBLIC API — INIT
// =============================================================================

void tcp_init(void)
{
    for (int i = 0; i < TCP_MAX_SOCKETS; i++)
    {
        memset(&sockets[i], 0, sizeof(sockets[i]));
        sockets[i].state = TCP_CLOSED;
    }
    printf("[TCP]: initialized (%d slots)\n", TCP_MAX_SOCKETS);
}

// =============================================================================
// PUBLIC API — LISTEN
// =============================================================================

int tcp_listen(uint16_t local_port, tcp_on_data_t on_data, tcp_on_close_t on_close)
{
    if (tcp_find_listener(local_port))
    {
        printf("[TCP]: port %u already listening\n", local_port);
        return -1;
    }
    struct tcp_socket *s = tcp_alloc_socket();
    if (!s)
    {
        printf("[TCP]: listen failed table full\n");
        return -1;
    }
    memset(s, 0, sizeof(*s));
    s->state = TCP_LISTEN;
    s->local_port = local_port;
    s->on_data = on_data;
    s->on_close = on_close;
    // printf("[TCP]: listening on port %u (slot %d)\n",
    //        local_port, tcp_socket_id(s));
    return tcp_socket_id(s);
}

// =============================================================================
// PUBLIC API — SEND
// =============================================================================

// int tcp_send(int sock_id, const void *data, uint16_t len)
// {
//     if (sock_id < 0 || sock_id >= TCP_MAX_SOCKETS)
//         return -1;

//     struct tcp_socket *s = &sockets[sock_id];

//     if (s->state != TCP_ESTABLISHED)
//     {
//         return -1;
//     }

//     // Check if there's space in the TX buffer
//     if (len > TCP_BUF_SIZE - s->tx_len)
//     {
//         printf("[TCP]: TX buffer full on socket %d (tx_len=%u, requested=%u)\n", 
//                sock_id, s->tx_len, len);
//         return -1;
//     }

//     // Copy data into TX buffer
//     memcpy(s->tx_buf + s->tx_len, data, len);
//     s->tx_len += len;

//     // Try to send as much as possible now
//     while (s->tx_len > 0)
//     {
//         uint32_t in_flight = s->snd_nxt - s->snd_una;
//         uint32_t window = s->snd_wnd > in_flight ? s->snd_wnd - in_flight : 0;
        
//         if (window == 0)
//             break;  // Can't send more, wait for ACK to open window

//         uint16_t send_len = s->tx_len;
//         if (send_len > window)
//             send_len = (uint16_t)window;
//         if (send_len > TCP_MSS)
//             send_len = TCP_MSS;

//         tcp_transmit(s,
//                      TCP_FLAG_ACK | TCP_FLAG_PSH,
//                      s->snd_nxt,
//                      s->rcv_nxt,
//                      s->tx_buf,      // ← BUG: always sends from start of buffer!
//                      send_len,
//                      0);

//         s->snd_nxt += send_len;
        
//         // *** CRITICAL FIX: Remove sent bytes from front of buffer ***
//         uint16_t remaining = s->tx_len - send_len;
//         for (uint16_t i = 0; i < remaining; i++)
//             s->tx_buf[i] = s->tx_buf[i + send_len];
//         s->tx_len = remaining;

//         if (s->retransmit_timer == 0)
//         {
//             s->retransmit_timer = TCP_RETRANSMIT_TICKS;
//             s->retransmit_count = 0;
//         }
//     }

//     return (int)len;
// }

int tcp_send(int sock_id, const void *data, uint16_t len)
{
    if (sock_id < 0 || sock_id >= TCP_MAX_SOCKETS)
        return -1;

    struct tcp_socket *s = &sockets[sock_id];

    if (s->state != TCP_ESTABLISHED)
        return -1;

    if (len > TCP_BUF_SIZE - s->tx_len)
    {
        printf("[TCP]: TX buffer full on socket %d\n", sock_id);
        return -1;
    }

    memcpy(s->tx_buf + s->tx_len, data, len);
    s->tx_len += len;

    while (s->tx_len > 0)
    {
        uint32_t in_flight = s->snd_nxt - s->snd_una;
        uint32_t window = s->snd_wnd > in_flight ? s->snd_wnd - in_flight : 0;
        if (window == 0)
            break;

        uint16_t send_len = s->tx_len;
        if (send_len > window) send_len = (uint16_t)window;
        if (send_len > TCP_MSS) send_len = TCP_MSS;

        tcp_transmit(s, TCP_FLAG_ACK | TCP_FLAG_PSH,
                     s->snd_nxt, s->rcv_nxt,
                     s->tx_buf, send_len, 0);

        s->snd_nxt += send_len;

        /* SHIFT buffer: remove sent bytes from front */
        uint16_t remaining = s->tx_len - send_len;
        for (uint16_t i = 0; i < remaining; i++)
            s->tx_buf[i] = s->tx_buf[i + send_len];
        s->tx_len = remaining;

        if (s->retransmit_timer == 0)
        {
            s->retransmit_timer = TCP_RETRANSMIT_TICKS;
            s->retransmit_count = 0;
        }
    }

    return (int)len;
}
// =============================================================================
// PUBLIC API — CLOSE
// =============================================================================

void tcp_close(int sock_id)
{
    if (sock_id < 0 || sock_id >= TCP_MAX_SOCKETS)
        return;

    struct tcp_socket *s = &sockets[sock_id];

    if (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT)
    {
        tcp_transmit(s, TCP_FLAG_FIN | TCP_FLAG_ACK,
                     s->snd_nxt, s->rcv_nxt, 0, 0, 0);
        s->snd_nxt++;

        s->state = (s->state == TCP_ESTABLISHED) ? TCP_FIN_WAIT_1 : TCP_LAST_ACK;

        // printf("[TCP]: socket %d -> %s\n", sock_id, tcp_state_name(s->state));

        s->retransmit_timer = TCP_RETRANSMIT_TICKS;
        s->retransmit_count = 0;
    }
}

// =============================================================================
// PART 2 — ADD tcp_connect() and tcp_get_state() TO tcp.c
// =============================================================================

int tcp_connect(uint32_t dst_ip,
                uint16_t src_port,
                uint16_t dst_port,
                tcp_on_data_t on_data,
                tcp_on_close_t on_close)
{
    struct tcp_socket *s = tcp_alloc_socket();
    if (!s)
    {
        printf("[TCP]: tcp_connect: no free socket\n");
        return -1;
    }

    memset(s, 0, sizeof(*s));
    s->state = TCP_SYN_SENT;
    s->local_port = src_port;
    s->remote_port = dst_port;
    s->remote_ip = dst_ip;

    s->iss = tcp_next_isn();
    s->snd_una = s->iss;
    s->snd_nxt = s->iss + 1;
    s->rcv_wnd = TCP_WINDOW_SIZE;
    s->on_data = on_data;
    s->on_close = on_close;

    // Send SYN
    tcp_transmit(s,
                 TCP_FLAG_SYN,
                 s->iss,
                 0,
                 0, 0,
                 1); // with MSS option

    s->retransmit_timer = TCP_RETRANSMIT_TICKS;
    s->retransmit_count = 0;

    // printf("[TCP]: tcp_connect: SYN sent to 0x%x:%u (slot %d)\n",
    //        dst_ip, dst_port, tcp_socket_id(s));

    return tcp_socket_id(s);
}

tcp_state_t tcp_get_state(int tcp_sock_id)
{
    if (tcp_sock_id < 0 || tcp_sock_id >= TCP_MAX_SOCKETS)
        return TCP_CLOSED;
    return sockets[tcp_sock_id].state;
}

// =============================================================================
// STATE MACHINE
//
// *** ROOT CAUSE FIX ***
// The original tcp_handle_packet set conn->remote_ip AFTER tcp_process()
// returned, but tcp_transmit() (called from inside tcp_process while
// handling the LISTEN state) had already used conn->remote_ip = 0 to build
// the SYN-ACK's IP destination field.  The SYN-ACK was sent to 0.0.0.0 and
// curl never saw it, causing endless SYN-ACK retransmits until timeout.
//
// Fix: src_ip is now passed into tcp_process() and set on the cloned socket
// BEFORE tcp_transmit() is called, so the SYN-ACK carries the correct
// destination IP address.
// =============================================================================

static void tcp_process(struct tcp_socket *s,
                        struct tcp_header *tcp,
                        uint8_t *data,
                        uint16_t data_len,
                        uint32_t src_ip) // ← added parameter
{
    int sock_id = tcp_socket_id(s);
    uint8_t flags = tcp->flags;
    uint32_t seg_seq = ntohl(tcp->seq_num);
    uint32_t seg_ack = ntohl(tcp->ack_num);

    // ------------------------------------------------------------------
    // LISTEN: only accept a clean SYN
    // ------------------------------------------------------------------
    if (s->state == TCP_LISTEN)
    {
        if (!(flags & TCP_FLAG_SYN) || (flags & TCP_FLAG_ACK))
            return;

        struct tcp_socket *conn = tcp_alloc_socket();
        if (!conn)
        {
            printf("[TCP]: no free socket for SYN on port %u\n", s->local_port);
            return;
        }

        conn->on_data = s->on_data;
        conn->on_close = s->on_close;

        conn->local_port = s->local_port;
        conn->remote_port = ntohs(tcp->src_port);

        // *** FIX: set remote_ip NOW, before tcp_transmit uses it ***
        conn->remote_ip = src_ip;

        conn->iss = tcp_next_isn();
        conn->snd_una = conn->iss;
        conn->snd_nxt = conn->iss + 1;
        conn->snd_wnd = ntohs(tcp->window);
        conn->rcv_nxt = seg_seq + 1;
        conn->rcv_wnd = TCP_WINDOW_SIZE;
        conn->state = TCP_SYN_RCVD;

        // SYN-ACK now has correct dest IP
        tcp_transmit(conn,
                     TCP_FLAG_SYN | TCP_FLAG_ACK,
                     conn->iss,
                     conn->rcv_nxt,
                     0, 0, 1);

        conn->retransmit_timer = TCP_RETRANSMIT_TICKS;
        conn->retransmit_count = 0;

        // printf("[TCP]: SYN from port %u -> slot %d SYN_RCVD  remote_ip=0x%x\n",
        //        conn->remote_port, tcp_socket_id(conn), conn->remote_ip);
        return;
    }

    // ------------------------------------------------------------------
    // RST — close unconditionally
    // ------------------------------------------------------------------
    if (flags & TCP_FLAG_RST)
    {
        // printf("[TCP]: RST on socket %d — closing\n", sock_id);
        if (s->on_close)
            s->on_close(sock_id);
        memset(s, 0, sizeof(*s));
        s->state = TCP_CLOSED;
        return;
    }

    // ------------------------------------------------------------------
    // SYN_SENT: we sent SYN, waiting for SYN-ACK
    // ------------------------------------------------------------------

    if (s->state == TCP_SYN_SENT)
    {
        if (!(flags & TCP_FLAG_SYN) || !(flags & TCP_FLAG_ACK))
            return;

        if (seg_ack != s->snd_nxt)
        {
            // printf("[TCP]: SYN_SENT bad ack=%u expected=%u\n",
            //        seg_ack, s->snd_nxt);
            return;
        }

        s->snd_una = seg_ack;
        s->snd_wnd = ntohs(tcp->window);
        s->rcv_nxt = seg_seq + 1;
        s->state = TCP_ESTABLISHED;
        s->retransmit_timer = 0;

        // Send final ACK to complete the handshake.
        tcp_transmit(s, TCP_FLAG_ACK,
                     s->snd_nxt, s->rcv_nxt, 0, 0, 0);

        // printf("[TCP]: socket %d ESTABLISHED (active open)\n", sock_id);
        return;
    }

    // ------------------------------------------------------------------
    // SYN_RCVD: wait for the final ACK of the handshake
    // ------------------------------------------------------------------
    if (s->state == TCP_SYN_RCVD)
    {
        if (!(flags & TCP_FLAG_ACK))
            return;

        if (seg_ack != s->snd_nxt)
        {
            // printf("[TCP]: SYN_RCVD bad ack=%u expected=%u\n",
            //        seg_ack, s->snd_nxt);
            return;
        }

        s->snd_una = seg_ack;
        s->snd_wnd = ntohs(tcp->window);
        s->state = TCP_ESTABLISHED;
        s->retransmit_timer = 0;

        // printf("[TCP]: socket %d ESTABLISHED  port %u  remote_ip=0x%x\n",
        //        sock_id, s->local_port, s->remote_ip);
        // Fall through — data may be piggybacked on the ACK.
    }

    // ------------------------------------------------------------------
    // ESTABLISHED: data exchange
    // ------------------------------------------------------------------
    if (s->state == TCP_ESTABLISHED)
    {

        if (flags & TCP_FLAG_ACK)
        {
            if (SEQ_GT(seg_ack, s->snd_una) && SEQ_LEQ(seg_ack, s->snd_nxt))
            {
                uint32_t acked = seg_ack - s->snd_una;

                if (acked <= s->tx_len)
                {
                    uint16_t remaining = s->tx_len - (uint16_t)acked;
                    for (uint16_t i = 0; i < remaining; i++)
                        s->tx_buf[i] = s->tx_buf[i + (uint16_t)acked];
                    s->tx_len = remaining;
                }
                else
                {
                    s->tx_len = 0;
                }

                s->snd_una = seg_ack;
                s->snd_wnd = ntohs(tcp->window);

                if (s->snd_una == s->snd_nxt)
                {
                    s->retransmit_timer = 0;
                    s->retransmit_count = 0;
                }
            }
        }

        if (data_len > 0)
        {
            if (seg_seq == s->rcv_nxt)
            {
                uint16_t space = TCP_BUF_SIZE - s->rx_len;
                uint16_t accept = data_len < space ? data_len : space;

                if (accept > 0)
                {
                    memcpy(s->rx_buf + s->rx_len, data, accept);
                    s->rx_len += accept;
                    s->rcv_nxt += accept;
                }

                tcp_transmit(s, TCP_FLAG_ACK,
                             s->snd_nxt, s->rcv_nxt, 0, 0, 0);

                if (accept > 0 && s->on_data)
                    s->on_data(sock_id, s->rx_buf, s->rx_len);

                s->rx_len = 0;
            }
            else
            {
                // Out-of-order: send duplicate ACK
                tcp_transmit(s, TCP_FLAG_ACK,
                             s->snd_nxt, s->rcv_nxt, 0, 0, 0);
            }
        }

        if (flags & TCP_FLAG_FIN)
        {
            s->rcv_nxt++;
            tcp_transmit(s, TCP_FLAG_ACK,
                         s->snd_nxt, s->rcv_nxt, 0, 0, 0);
            s->state = TCP_CLOSE_WAIT;
            // printf("[TCP]: socket %d -> CLOSE_WAIT\n", sock_id);
            if (s->on_close)
                s->on_close(sock_id);
        }

        return;
    }

    // ------------------------------------------------------------------
    // FIN_WAIT_1: we sent FIN, waiting for ACK
    // ------------------------------------------------------------------
    if (s->state == TCP_FIN_WAIT_1)
    {
        if ((flags & TCP_FLAG_ACK) && seg_ack == s->snd_nxt)
        {
            s->snd_una = seg_ack;
            s->retransmit_timer = 0;
            s->state = TCP_FIN_WAIT_2;
            // printf("[TCP]: socket %d -> FIN_WAIT_2\n", sock_id);
        }
        if (flags & TCP_FLAG_FIN)
        {
            s->rcv_nxt++;
            tcp_transmit(s, TCP_FLAG_ACK, s->snd_nxt, s->rcv_nxt, 0, 0, 0);
            s->state = TCP_TIME_WAIT;
            s->timewait_timer = TCP_TIMEWAIT_TICKS;
            // printf("[TCP]: socket %d -> TIME_WAIT (simultaneous close)\n", sock_id);
        }
        return;
    }

    // ------------------------------------------------------------------
    // FIN_WAIT_2: our FIN ACK'd, waiting for remote FIN
    // ------------------------------------------------------------------
    if (s->state == TCP_FIN_WAIT_2)
    {
        if (flags & TCP_FLAG_FIN)
        {
            s->rcv_nxt++;
            tcp_transmit(s, TCP_FLAG_ACK, s->snd_nxt, s->rcv_nxt, 0, 0, 0);
            s->state = TCP_TIME_WAIT;
            s->timewait_timer = TCP_TIMEWAIT_TICKS;
            // printf("[TCP]: socket %d -> TIME_WAIT\n", sock_id);
        }
        return;
    }

    // ------------------------------------------------------------------
    // LAST_ACK: we sent FIN after CLOSE_WAIT, waiting for final ACK
    // ------------------------------------------------------------------
    if (s->state == TCP_LAST_ACK)
    {
        if ((flags & TCP_FLAG_ACK) && seg_ack == s->snd_nxt)
        {
            // printf("[TCP]: socket %d CLOSED (LAST_ACK complete)\n", sock_id);
            memset(s, 0, sizeof(*s));
            s->state = TCP_CLOSED;
        }
        return;
    }

    // ------------------------------------------------------------------
    // TIME_WAIT: re-ACK any duplicate FIN, reset timer
    // ------------------------------------------------------------------
    if (s->state == TCP_TIME_WAIT)
    {
        if (flags & TCP_FLAG_FIN)
        {
            tcp_transmit(s, TCP_FLAG_ACK, s->snd_nxt, s->rcv_nxt, 0, 0, 0);
            s->timewait_timer = TCP_TIMEWAIT_TICKS;
        }
        return;
    }
}

// =============================================================================
// PUBLIC API — RECEIVE ENTRY POINT
// =============================================================================

void tcp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr)
{
    if (length < sizeof(struct tcp_header))
        return;

    struct tcp_header *tcp = (struct tcp_header *)payload;
    uint16_t src_port = ntohs(tcp->src_port);
    uint16_t dst_port = ntohs(tcp->dst_port);
    uint16_t ip_total = ntohs(ip_hdr->total_length);
    uint8_t ip_ihl = (ip_hdr->version_ihl & 0x0F) * 4;
    uint16_t data_len = tcp_data_length(ip_total, ip_ihl, tcp->data_offset);
    uint8_t *data = (uint8_t *)tcp + ((tcp->data_offset >> 4) * 4);

    struct eth_header *eth =
        (struct eth_header *)((uint8_t *)ip_hdr - sizeof(struct eth_header));

    // Learn MAC from every incoming packet so udp/tcp can reply immediately.
    arp_cache_update(ip_hdr->src_ip, eth->src_mac);

    // printf("[TCP RX]: src=%u dst=%u seq=%u ack=%u flags=0x%x data=%u\n",
    //        src_port, dst_port,
    //        ntohl(tcp->seq_num), ntohl(tcp->ack_num),
    //        tcp->flags, data_len);

    // Existing connection?
    struct tcp_socket *s =
        tcp_find_socket(ip_hdr->src_ip, src_port, dst_port);

    if (s)
    {
        tcp_process(s, tcp, data, data_len, ip_hdr->src_ip);
        return;
    }

    // Listener?
    struct tcp_socket *listener = tcp_find_listener(dst_port);
    if (listener)
    {
        // src_ip passed in directly — conn->remote_ip set inside tcp_process
        // before tcp_transmit() fires, so SYN-ACK has the correct dest IP.
        tcp_process(listener, tcp, data, data_len, ip_hdr->src_ip);
        return;
    }

    // Nothing — RST
    // printf("[TCP]: no listener on port %u — RST\n", dst_port);
    tcp_send_rst(ip_hdr->src_ip,
                 dst_port, src_port,
                 0, ntohl(tcp->seq_num) + 1);
}

// =============================================================================
// PUBLIC API — TIMER TICK
// =============================================================================

void tcp_tick(void)
{
    for (int i = 0; i < TCP_MAX_SOCKETS; i++)
    {
        struct tcp_socket *s = &sockets[i];

        if (s->state == TCP_TIME_WAIT)
        {
            if (s->timewait_timer > 0)
            {
                s->timewait_timer--;
                if (s->timewait_timer == 0)
                {
                    // printf("[TCP]: socket %d TIME_WAIT -> CLOSED\n", i);
                    memset(s, 0, sizeof(*s));
                    s->state = TCP_CLOSED;
                }
            }
            continue;
        }

        if (s->retransmit_timer > 0)
        {
            s->retransmit_timer--;

            if (s->retransmit_timer == 0)
            {
                if (s->retransmit_count >= TCP_MAX_RETRANSMITS)
                {
                    // printf("[TCP]: socket %d max retransmits -> CLOSED\n", i);
                    if (s->on_close)
                        s->on_close(i);
                    memset(s, 0, sizeof(*s));
                    s->state = TCP_CLOSED;
                    continue;
                }

                s->retransmit_count++;
                // printf("[TCP]: socket %d retransmit #%d (%s)\n",
                //        i, s->retransmit_count, tcp_state_name(s->state));

                if (s->state == TCP_SYN_SENT)
                {
                    tcp_transmit(s, TCP_FLAG_SYN, s->iss, 0, 0, 0, 1);
                }
                else if (s->state == TCP_SYN_RCVD)
                {
                    tcp_transmit(s, TCP_FLAG_SYN | TCP_FLAG_ACK,
                                 s->iss, s->rcv_nxt, 0, 0, 1);
                }
                else if (s->state == TCP_ESTABLISHED && s->tx_len > 0)
                {
                    uint16_t resend = s->tx_len < TCP_MSS ? s->tx_len : TCP_MSS;
                    tcp_transmit(s, TCP_FLAG_ACK | TCP_FLAG_PSH,
                                 s->snd_una, s->rcv_nxt,
                                 s->tx_buf, resend, 0);
                }
                else if (s->state == TCP_FIN_WAIT_1 ||
                         s->state == TCP_LAST_ACK)
                {
                    tcp_transmit(s, TCP_FLAG_FIN | TCP_FLAG_ACK,
                                 s->snd_nxt - 1, s->rcv_nxt, 0, 0, 0);
                }

                s->retransmit_timer = TCP_RETRANSMIT_TICKS;
            }
        }
    }
}

// =============================================================================
// BUILT-IN HTTP/1.0 DEMO SERVER
// =============================================================================

static const char HTTP_RESPONSE[] =
    "HTTP/1.0 200 OK\r\n"
    "Content-Type: text/html\r\n"
    "Connection: close\r\n"
    "\r\n"
    "<!DOCTYPE html><html><head>"
    "<title>BabsonOS</title>"
    "<style>"
    "body{font-family:monospace;background:#0a0a0a;color:#00ff41;"
    "display:flex;align-items:center;justify-content:center;"
    "height:100vh;margin:0;}"
    "h1{font-size:3em;text-shadow:0 0 20px #00ff41;}"
    "p{color:#aaa;}"
    "</style></head><body>"
    "<div><h1>BabsonOS</h1>"
    "<p>TCP/IP stack running on bare metal x86.</p>"
    "<p>e1000 &bull; ARP &bull; ICMP &bull; UDP &bull; TCP</p>"
    "</div></body></html>\r\n";

void http_on_data(int sock_id, const uint8_t *data, uint16_t len)
{
    if (len < 4)
        return;

    const char *req = (const char *)data;
    int is_get = (req[0] == 'G' && req[1] == 'E' && req[2] == 'T' && req[3] == ' ');
    int is_head = (req[0] == 'H' && req[1] == 'E' && req[2] == 'A' && req[3] == 'D');

    if (!is_get && !is_head)
    {
        const char *bad = "HTTP/1.0 400 Bad Request\r\nConnection: close\r\n\r\n";
        uint16_t bad_len = 0;
        while (bad[bad_len])
            bad_len++;
        tcp_send(sock_id, bad, bad_len);
        tcp_close(sock_id);
        return;
    }

    printf("[HTTP]: GET on socket %d\n", sock_id);

    uint16_t resp_len = 0;
    while (HTTP_RESPONSE[resp_len])
        resp_len++;

    tcp_send(sock_id, HTTP_RESPONSE, resp_len);
    tcp_close(sock_id);
}

void http_on_close(int sock_id)

{
    printf("[HTTP]: connection %d closed\n", sock_id);
}
