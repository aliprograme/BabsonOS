#ifndef E1000_H
#define E1000_H

#include <stdint.h>
#include "util.h"

// =============================================================================
// KERNEL VIRTUAL MEMORY MANAGER FLAGS
// =============================================================================

#define PAGE_FLAG_DMA_NOCACHE \
    (PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | PAGE_FLAG_USER | PAGE_FLAG_PWT | PAGE_FLAG_PCD)

// =============================================================================
// IP / BYTE-ORDER HELPERS (shared across network stack)
// =============================================================================

#define MAKE_IP(a,b,c,d) \
    ((uint32_t)(((uint32_t)(d)<<24)|((uint32_t)(c)<<16)|((uint32_t)(b)<<8)|(uint32_t)(a)))

#define KERNEL_STATIC_IP       MAKE_IP(10, 0, 2, 50) //0x0A000232 
#define KERNEL_SUBNET_MASK     MAKE_IP(255, 255, 255, 0) //0xFFFFFF00
#define KERNEL_DEFAULT_GATEWAY MAKE_IP(10, 0, 2, 1) //0x0A000201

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
// ETHERNET / ARP / IP CONSTANTS (shared)
// =============================================================================

#define ETH_TYPE_ARP   0x0806 // ARP packet
#define ETH_TYPE_IPV4  0x0800 // IPv4 packet
#define ARP_OP_REQUEST 1 // ARP request
#define ARP_OP_REPLY   2 // ARP reply
#define PROTO_ICMP     1 // ICMP (for IPv4)
#define PROTO_UDP      17 // UDP (for IPv4)
#define PROTO_TCP      6 // TCP (for IPv4)

// =============================================================================
// DRIVER-GLOBAL STATE (extern — defined in e1000.c)
// =============================================================================

extern volatile uint32_t *e1000_mem_base;
extern uint8_t  e1000_irq;
extern uint8_t  mac_address[6];

// =============================================================================
// REGISTER OFFSETS
// =============================================================================

#define E1000_REG_CTRL   0x00000 // Device Control
#define E1000_REG_STATUS 0x00008 // Device Status
#define E1000_REG_EERD   0x00014 // EEPROM Read
#define E1000_REG_ICR    0x000C0 // Interrupt Cause Read
#define E1000_REG_IMS    0x000D0 // Interrupt Mask Set 
#define E1000_REG_IMC    0x000D8 // Interrupt Mask Clear

#define E1000_REG_RBAL  0x02800 // Receive Base Address Low
#define E1000_REG_RBAH  0x02804 // Receive Base Address High
#define E1000_REG_RDLEN 0x02808 // Receive Descriptor Length
#define E1000_REG_RDH   0x02810 // Receive Descriptor Head
#define E1000_REG_RDT   0x02818 // Receive Descriptor Tail
#define E1000_REG_RCTL  0x00100 // Receive Control

#define E1000_REG_TBAL  0x03800 // Transmit Base Address Low
#define E1000_REG_TBAH  0x03804 // Transmit Base Address High
#define E1000_REG_TDLEN 0x03808 // Transmit Descriptor Length
#define E1000_REG_TDH   0x03810 // Transmit Descriptor Head
#define E1000_REG_TDT   0x03818 // Transmit Descriptor Tail
#define E1000_REG_TCTL  0x00400 // Transmit Control
#define E1000_REG_TIPG  0x00410 // Transmit Inter-Packet Gap

// =============================================================================
// BIT FIELDS
// =============================================================================

#define E1000_CTRL_ASDE  (1<<5) // Auto-Speed Detection Enable
#define E1000_CTRL_SLU   (1<<6) // Set Link Up (force link status to "up" regardless of actual state)
#define E1000_CTRL_RST   (1<<26) // Global Device Reset

#define E1000_RCTL_EN     (1<<1) // Receiver Enable
#define E1000_RCTL_SBP    (1<<2) // Store Bad Packets (pass them to host instead of dropping)
#define E1000_RCTL_BAM    (1<<15) // Broadcast Accept Mode (accept packets with all-ones dest MAC)
#define E1000_RCTL_SZ_2048 0x00000000 // Buffer size 2048 (no shift)
#define E1000_RCTL_SECRC  (1<<26) // Strip Ethernet CRC (4 bytes) from end of received packet

#define E1000_TCTL_EN   (1<<1) // Transmit Enable
#define E1000_TCTL_PSP  (1<<3) // Pad Short Packets (automatically pad packets shorter than 64 bytes to 64 bytes)
#define E1000_TCTL_CT_SHIFT  4 // Collision Threshold (number of attempts before giving up and dropping the packet)
#define E1000_TCTL_COLD_SHF 12 // Collision Distance (for full-duplex mode, typically set to the length of the longest packet that can be sent/received in one piece)

#define E1000_TXD_CMD_EOP  (1<<0) // End of Packet
#define E1000_TXD_CMD_IFCS (1<<1) // Insert FCS
#define E1000_TXD_CMD_RS   (1<<3) // Report Status
#define E1000_TXD_STAT_DD  0x01 // Descriptor Done

#define E1000_IMS_TXDW  (1<<0) // Transmit Descriptor Written Back (a descriptor's DD bit was set by hardware, meaning the packet has been sent and the buffer can be reused)
#define E1000_IMS_LSC   (1<<2) // Link Status Change (link went up or down)
#define E1000_IMS_RXSEQ (1<<3) // Receiver Sequence Error (hardware detected an out-of-order packet, which can indicate a duplex mismatch or other link problem)
#define E1000_IMS_RXT0  (1<<7) // Receiver Timer Interrupt (indicates a new packet has been received and is waiting in the RX ring)

#define E1000_RXD_STAT_DD  (1<<0) // Descriptor Done (hardware has filled this slot with a received packet and it's ready for the driver to process)
#define E1000_RXD_STAT_EOP (1<<1) // End of Packet (this slot contains the end of a received packet; if not set, the packet continues in the next slot(s))

// =============================================================================
// RING SIZING
// =============================================================================

#define NUM_RX_DESCRIPTORS 128
#define NUM_TX_DESCRIPTORS 128

#define RX_BUFFER_SIZE     2048
#define TX_BUFFER_SIZE     2048
#define RX_BUF_PAGE_STRIDE 0x1000 // 4KB, the size of a memory page; this is the required spacing between the physical addresses of consecutive RX buffers in the ring (the hardware will ignore the low 12 bits of the address when fetching buffers, so they must be spaced at least 4096 bytes apart to avoid aliasing)
#define TX_BUF_PAGE_STRIDE 0x1000

// =============================================================================
// DESCRIPTOR STRUCTURES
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
    uint64_t buffer_addr; // Physical address of the data buffer for this slot
    uint16_t length;
    uint8_t  cso; // Checksum Offset (for TSO, not used in this driver)
    uint8_t  cmd;
    uint8_t  status;
    uint8_t  css; // Checksum Start (for TSO, not used in this driver)
    uint16_t special;
} __attribute__((packed));

// =============================================================================
// DRIVER API (exposed to rest of kernel)
// =============================================================================

void e1000_init(uint32_t phys_bar0, uint8_t irq_line);
int  e1000_send_packet(const void *packet_data, uint16_t length);
void e1000_poll_once(void);

void debug_trigger_e1000_interrupt_soft(void);
void debug_trigger_e1000_via_nic(void);

// Shared utility
uint16_t internet_checksum(const void *addr, uint32_t len);

#endif