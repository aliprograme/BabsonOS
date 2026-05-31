#ifndef E1000_H
#define E1000_H

#include "stdint.h"
#include "util.h"
// =============================================================================
// KERNEL VIRTUAL MEMORY MANAGER FLAGS
// =============================================================================

// PWT + PCD: write-through + cache-disable so DMA writes land directly in RAM,
// bypassing the CPU cache entirely.  Critical for DMA ring buffers.
#define PAGE_FLAG_DMA_NOCACHE \
    (PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | PAGE_FLAG_USER | PAGE_FLAG_PWT | PAGE_FLAG_PCD)

// =============================================================================
// IP / BYTE-ORDER HELPERS
// =============================================================================
//
// MAKE_IP produces a 32-bit value in network byte order (big-endian bit pattern)
// so it matches raw wire data read directly into a uint32_t on little-endian x86.
// 192.168.1.50 → 0xC0A80132.
//
// AFTER (correct — little-endian value, matches x86 uint32_t cast of wire bytes):
#define MAKE_IP(a,b,c,d) \
    ((uint32_t)(((uint32_t)(d)<<24)|((uint32_t)(c)<<16)|((uint32_t)(b)<<8)|(uint32_t)(a)))

#define KERNEL_STATIC_IP  MAKE_IP(192, 168, 1, 50)   // 0xC0A80132

#define htons(v) ((uint16_t)((((v)&0xFF00U)>>8)|(((v)&0x00FFU)<<8)))
#define ntohs(v) htons(v)

#define htonl(v) ((uint32_t)((((v)&0xFF000000UL)>>24)|(((v)&0x00FF0000UL)>>8) \
                             |(((v)&0x0000FF00UL)<<8) |(((v)&0x000000FFUL)<<24)))
#define ntohl(v) htonl(v)

// =============================================================================
// MMIO ACCESS
// =============================================================================

#define E1000_REG_WRITE(off,val) \
    (*(volatile uint32_t *)((uint32_t)e1000_mem_base+(off)) = (val))
#define E1000_REG_READ(off) \
    (*(volatile uint32_t *)((uint32_t)e1000_mem_base+(off)))

// =============================================================================
// ETHERNET / ARP / IP CONSTANTS
// =============================================================================

#define ETH_TYPE_ARP   0x0806
#define ETH_TYPE_IPV4  0x0800
#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY   2
#define PROTO_ICMP     1
#define PROTO_UDP 17

// =============================================================================
// DRIVER-GLOBAL STATE
// =============================================================================

static volatile uint32_t *e1000_mem_base = NULL;
static uint8_t  e1000_irq = 0;
static uint8_t  mac_address[6] = {0};

// =============================================================================
// REGISTER OFFSETS
// =============================================================================

#define E1000_REG_CTRL   0x00000
#define E1000_REG_STATUS 0x00008
#define E1000_REG_EERD   0x00014
#define E1000_REG_ICR    0x000C0
#define E1000_REG_IMS    0x000D0
#define E1000_REG_IMC    0x000D8

#define E1000_REG_RBAL  0x02800
#define E1000_REG_RBAH  0x02804
#define E1000_REG_RDLEN 0x02808
#define E1000_REG_RDH   0x02810
#define E1000_REG_RDT   0x02818
#define E1000_REG_RCTL  0x00100

#define E1000_REG_TBAL  0x03800
#define E1000_REG_TBAH  0x03804
#define E1000_REG_TDLEN 0x03808
#define E1000_REG_TDH   0x03810
#define E1000_REG_TDT   0x03818
#define E1000_REG_TCTL  0x00400
#define E1000_REG_TIPG  0x00410

// =============================================================================
// BIT FIELDS
// =============================================================================

#define E1000_CTRL_ASDE  (1<<5)
#define E1000_CTRL_SLU   (1<<6)
#define E1000_CTRL_RST   (1<<26)

#define E1000_RCTL_EN     (1<<1)
#define E1000_RCTL_SBP    (1<<2)
#define E1000_RCTL_BAM    (1<<15)
#define E1000_RCTL_SZ_2048 0x00000000
#define E1000_RCTL_SECRC  (1<<26)

#define E1000_TCTL_EN   (1<<1)
#define E1000_TCTL_PSP  (1<<3)
#define E1000_TCTL_CT_SHIFT  4
#define E1000_TCTL_COLD_SHF 12

#define E1000_TXD_CMD_EOP  (1<<0)
#define E1000_TXD_CMD_IFCS (1<<1)
#define E1000_TXD_CMD_RS   (1<<3)
#define E1000_TXD_STAT_DD  0x01

#define E1000_IMS_TXDW  (1<<0)
#define E1000_IMS_LSC   (1<<2)
#define E1000_IMS_RXSEQ (1<<3)
#define E1000_IMS_RXT0  (1<<7)

#define E1000_RXD_STAT_DD  (1<<0)
#define E1000_RXD_STAT_EOP (1<<1)

// =============================================================================
// RING SIZING
// =============================================================================

#define NUM_RX_DESCRIPTORS 128
#define NUM_TX_DESCRIPTORS 128

// Each buffer occupies exactly one 4 KiB page.
//
// *** ROOT CAUSE FIX ***
// The original code used RX_BUFFER_SIZE = 2048 as the virtual address stride,
// so consecutive slots (0,1), (2,3), … shared the same 4 KiB page.  When slot 1
// called memMapPage() it remapped the page already used by slot 0, pointing it at
// a different physical frame.  The hardware's DMA for slot 0 still targeted the
// old physical frame, while the CPU read the newly mapped one — which was
// freshly zeroed — producing the all-zero buffer contents seen in the debug output.
//
// Fix: stride virtual addresses by one full page (0x1000) per slot.  The NIC
// only needs 2048 bytes per buffer, but every slot gets its own dedicated page
// so mappings never alias.
//
#define RX_BUFFER_SIZE    2048      // NIC writes at most this many bytes per slot
#define TX_BUFFER_SIZE    2048      // We never send more than this per frame
#define RX_BUF_PAGE_STRIDE 0x1000  // Virtual address step between RX buffer slots
#define TX_BUF_PAGE_STRIDE 0x1000  // Virtual address step between TX buffer slots

// =============================================================================
// DESCRIPTOR STRUCTURES (must be exactly 16 bytes)
// =============================================================================

struct e1000_rx_desc {
    uint64_t buffer_addr;
    uint16_t length;
    uint16_t checksum;
    uint8_t  status;
    uint8_t  errors;
    uint16_t special;
} __attribute__((packed));

struct e1000_tx_desc {
    uint64_t buffer_addr;
    uint16_t length;
    uint8_t  cso;
    uint8_t  cmd;
    uint8_t  status;
    uint8_t  css;
    uint16_t special;
} __attribute__((packed));

// =============================================================================
// PROTOCOL HEADERS
// =============================================================================

struct eth_header {
    uint8_t  dest_mac[6];
    uint8_t  src_mac[6];
    uint16_t ethertype;
} __attribute__((packed));

struct arp_packet {
    uint16_t hardware_type;
    uint16_t protocol_type;
    uint8_t  hw_addr_len;
    uint8_t  proto_addr_len;
    uint16_t operation;
    uint8_t  sender_mac[6];
    uint32_t sender_ip;
    uint8_t  target_mac[6];
    uint32_t target_ip;
} __attribute__((packed));

struct ip_header {
    uint8_t  version_ihl;
    uint8_t  type_of_service;
    uint16_t total_length;
    uint16_t identification;
    uint16_t flags_fragment;
    uint8_t  time_to_live;
    uint8_t  protocol;
    uint16_t header_checksum;
    uint32_t src_ip;
    uint32_t dest_ip;
} __attribute__((packed));

struct icmp_packet {
    uint8_t  type;
    uint8_t  code;
    uint16_t checksum;
    uint16_t id;
    uint16_t sequence;
} __attribute__((packed));

// =============================================================================
// FORWARD DECLARATIONS
// =============================================================================

void     ethernet_handle_packet(void *packet_data, uint16_t length);
void     arp_handle_packet(void *payload, uint16_t length);
void     ip_handle_packet(void *payload, uint16_t length);
void     icmp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr);
uint16_t internet_checksum(void *addr, int count);

// Expose the initialization routine to the PCI Scanner
void e1000_init(uint32_t phys_bar0, uint8_t irq_line);

// Expose the transmission routine to your future network stack
int e1000_send_packet(const void *packet_data, uint16_t length);

// Expose the polling function so your main loop can call it
void e1000_poll_once(void);

void debug_trigger_e1000_interrupt_soft(void);

void debug_trigger_e1000_via_nic(void);

#endif