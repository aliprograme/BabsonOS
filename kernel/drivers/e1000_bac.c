#include "e1000.h"
#include "stdint.h"
#include "stdio.h"
#include "idt.h"
#include "memory.h"
#include "udp.h"

// =============================================================================
// RING BUFFER STATE
// =============================================================================

static volatile struct e1000_rx_desc *volatile rx_ring = NULL;
static volatile struct e1000_tx_desc *volatile tx_ring = NULL;

static uint8_t *rx_buffers[NUM_RX_DESCRIPTORS];
static uint8_t *tx_buffers[NUM_TX_DESCRIPTORS];

static uint16_t rx_current_idx = 0;
static uint16_t tx_current_idx = 0;

// =============================================================================
// TRANSMIT PATH
// =============================================================================

int e1000_send_packet(const void *packet_data, uint16_t length)
{
    if (length > TX_BUFFER_SIZE)
    {
        printf("[E1000 TX ERROR]: length %u > TX_BUFFER_SIZE %u\n", length, TX_BUFFER_SIZE);
        return -1;
    }

    uint16_t idx = tx_current_idx;

    // Ring-full check: if RS was set and DD is still clear, hardware hasn't
    // finished with this slot yet.
    if ((tx_ring[idx].cmd & E1000_TXD_CMD_RS) &&
        !(tx_ring[idx].status & E1000_TXD_STAT_DD))
    {
        printf("[E1000 TX ERROR]: TX ring full at index %u\n", idx);
        return -1;
    }

    // Copy frame into the uncached DMA buffer for this slot.
    volatile uint8_t *dst = tx_buffers[idx];
    const uint8_t *src = (const uint8_t *)packet_data;
    for (uint16_t i = 0; i < length; i++)
        dst[i] = src[i];

    tx_ring[idx].length = length;
    tx_ring[idx].status = 0;
    tx_ring[idx].cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS;

    tx_current_idx = (idx + 1) % NUM_TX_DESCRIPTORS;

    // sfence: guarantee all descriptor writes are visible to the NIC before we
    // write the tail register that wakes the DMA engine.
    __asm__ volatile("sfence" ::: "memory");

    E1000_REG_WRITE(E1000_REG_TDT, tx_current_idx);

    printf("[E1000 TX]: sent %u bytes from slot %u  (new TDT=%u)\n",
           length, idx, tx_current_idx);
    return 0;
}

// =============================================================================
// INTERRUPT SERVICE ROUTINE
// =============================================================================

void e1000_handle_interrupt(struct InterruptRegisters *regs)
{
    (void)regs;
    // printf("[E1000]: INTERRUPT RECEIVED\n");

    uint32_t icr = E1000_REG_READ(E1000_REG_ICR);
    // printf("[E1000]: ICR = 0x%x\n", icr);

    if (icr == 0)
    {
        printf("[E1000]: Spurious interrupt (ICR=0)\n");
        return;
    }

    if (icr & E1000_IMS_LSC)
        printf("[E1000]: Link status change\n");

    if (icr & E1000_IMS_RXT0)
    {
        // printf("[E1000]: RX interrupt draining ring\n");

        while (rx_ring[rx_current_idx].status & E1000_RXD_STAT_DD)
        {
            uint16_t len = rx_ring[rx_current_idx].length;
            printf("[E1000]: Packet RX slot %d  len=%u\n", rx_current_idx, len);

            ethernet_handle_packet((void *)rx_buffers[rx_current_idx], len);

            // Clear status to hand the slot back to hardware.
            rx_ring[rx_current_idx].status = 0;

            uint16_t done = rx_current_idx;
            rx_current_idx = (rx_current_idx + 1) % NUM_RX_DESCRIPTORS;

            // Advance RDT to tell the NIC it may reuse this slot.
            E1000_REG_WRITE(E1000_REG_RDT, done);
        }
    }
}

void e1000_register_interrupt_handler(void)
{
    printf("[E1000]: Registering IRQ %d handler\n", e1000_irq);
    irq_install_handler(e1000_irq, e1000_handle_interrupt);
    printf("[E1000]: IRQ handler installed\n");
}

// =============================================================================
// EEPROM + MAC ADDRESS
// =============================================================================

uint16_t e1000_eeprom_read(uint32_t address)
{
    E1000_REG_WRITE(E1000_REG_EERD, (address << 8) | 0x01);
    uint32_t eerd = 0;
    int timeout = 0;
    while (!((eerd = E1000_REG_READ(E1000_REG_EERD)) & 0x10))
    {
        if (++timeout > 100000)
            return 0;
    }
    return (uint16_t)(eerd >> 16);
}

void e1000_fetch_mac(void)
{
    uint16_t w;
    w = e1000_eeprom_read(0);
    mac_address[0] = (uint8_t)(w & 0xFF);
    mac_address[1] = (uint8_t)(w >> 8);
    w = e1000_eeprom_read(1);
    mac_address[2] = (uint8_t)(w & 0xFF);
    mac_address[3] = (uint8_t)(w >> 8);
    w = e1000_eeprom_read(2);
    mac_address[4] = (uint8_t)(w & 0xFF);
    mac_address[5] = (uint8_t)(w >> 8);

    printf("[E1000]: MAC = %x:%x:%x:%x:%x:%x\n",
           mac_address[0], mac_address[1], mac_address[2],
           mac_address[3], mac_address[4], mac_address[5]);
}

// =============================================================================
// RX RING INIT
// =============================================================================
//
// Virtual layout (all higher-half, all page-aligned):
//
//   0xC03A0000  — RX descriptor ring  (1 page, holds 128 × 16 B descriptors)
//   0xC0400000  — rx_buffers[0]       (1 page = 4 KiB, NIC uses first 2 KiB)
//   0xC0401000  — rx_buffers[1]
//   ...
//   0xC047F000  — rx_buffers[127]
//
// Each slot gets its OWN page.  The stride is RX_BUF_PAGE_STRIDE (0x1000).
// Previously the stride was 2048 (RX_BUFFER_SIZE), causing pairs of slots to
// share a page and memMapPage() to remap the physical frame under the first
// slot when the second slot was initialised — leaving the hardware's DMA
// pointing at a stale (zeroed) frame while the CPU read a freshly-mapped one.
//
static void e1000_init_rx(void)
{
    // --- Descriptor ring ---
    uint32_t ring_phys = pmmAllocPageFrame();
    uint32_t ring_virt = 0xC03A0000;
    printf("[E1000 RX INIT]: ring_phys=0x%x  ring_virt=0x%x\n", ring_phys, ring_virt);

    memMapPage(ring_virt, ring_phys, PAGE_FLAG_DMA_NOCACHE);
    rx_ring = (volatile struct e1000_rx_desc *)ring_virt;
    memset((void *)rx_ring, 0, NUM_RX_DESCRIPTORS * sizeof(struct e1000_rx_desc));

    // --- Per-slot DMA buffers ---
    uint32_t buf_virt_base = 0xC0400000;

    for (int i = 0; i < NUM_RX_DESCRIPTORS; i++)
    {
        uint32_t buf_phys = pmmAllocPageFrame();

        // *** FIX: stride by one full page, not by RX_BUFFER_SIZE ***
        uint32_t buf_virt = buf_virt_base + (i * RX_BUF_PAGE_STRIDE);

        memMapPage(buf_virt, buf_phys, PAGE_FLAG_DMA_NOCACHE);

        rx_buffers[i] = (uint8_t *)buf_virt;
        rx_ring[i].buffer_addr = (uint64_t)buf_phys; // hardware sees phys
        rx_ring[i].status = 0;

        if (i < 4) // Print first 4 slots for verification
            printf("[E1000 RX INIT]: slot %d  buf_phys=0x%x  buf_virt=0x%x"
                   "  desc.buffer_addr=0x%x\n",
                   i, buf_phys, buf_virt, (uint32_t)rx_ring[i].buffer_addr);
    }

    // --- Hardware registers ---
    E1000_REG_WRITE(E1000_REG_RBAL, ring_phys);
    E1000_REG_WRITE(E1000_REG_RBAH, 0);
    E1000_REG_WRITE(E1000_REG_RDLEN, NUM_RX_DESCRIPTORS * sizeof(struct e1000_rx_desc));
    E1000_REG_WRITE(E1000_REG_RDH, 0);
    E1000_REG_WRITE(E1000_REG_RDT, NUM_RX_DESCRIPTORS - 1);
    rx_current_idx = 0;

    E1000_REG_WRITE(E1000_REG_RCTL,
                    E1000_RCTL_EN |
                        E1000_RCTL_SBP |
                        E1000_RCTL_BAM |
                        E1000_RCTL_SECRC |
                        E1000_RCTL_SZ_2048);

    printf("[E1000 RX INIT]: complete  RBAL=0x%x\n", ring_phys);
}

// =============================================================================
// TX RING INIT
// =============================================================================
//
// Virtual layout:
//
//   0xC03B0000  — TX descriptor ring  (1 page)
//   0xC0500000  — tx_buffers[0]       (1 page each, TX_BUF_PAGE_STRIDE apart)
//   0xC0501000  — tx_buffers[1]
//   ...
//
static void e1000_init_tx(void)
{
    // --- Descriptor ring ---
    uint32_t ring_phys = pmmAllocPageFrame();
    uint32_t ring_virt = 0xC03B0000;
    printf("[E1000 TX INIT]: ring_phys=0x%x  ring_virt=0x%x\n", ring_phys, ring_virt);

    memMapPage(ring_virt, ring_phys, PAGE_FLAG_DMA_NOCACHE);
    tx_ring = (volatile struct e1000_tx_desc *)ring_virt;
    memset((void *)tx_ring, 0, NUM_TX_DESCRIPTORS * sizeof(struct e1000_tx_desc));

    // --- Per-slot DMA buffers ---
    uint32_t buf_virt_base = 0xC0500000;

    for (int i = 0; i < NUM_TX_DESCRIPTORS; i++)
    {
        uint32_t buf_phys = pmmAllocPageFrame();

        // *** FIX: stride by one full page ***
        uint32_t buf_virt = buf_virt_base + (i * TX_BUF_PAGE_STRIDE);

        memMapPage(buf_virt, buf_phys, PAGE_FLAG_DMA_NOCACHE);

        tx_buffers[i] = (uint8_t *)buf_virt;
        memset(tx_buffers[i], 0, TX_BUFFER_SIZE); // zero the frame before handing to NIC

        tx_ring[i].buffer_addr = (uint64_t)buf_phys;
        tx_ring[i].status = 0;
        tx_ring[i].cmd = 0;

        if (i < 4)
            printf("[E1000 TX INIT]: slot %d  buf_phys=0x%x  buf_virt=0x%x\n",
                   i, buf_phys, buf_virt);
    }

    // --- Hardware registers ---
    E1000_REG_WRITE(E1000_REG_TBAL, ring_phys);
    E1000_REG_WRITE(E1000_REG_TBAH, 0);
    E1000_REG_WRITE(E1000_REG_TDLEN, NUM_TX_DESCRIPTORS * sizeof(struct e1000_tx_desc));
    E1000_REG_WRITE(E1000_REG_TDH, 0);
    E1000_REG_WRITE(E1000_REG_TDT, 0);
    tx_current_idx = 0;

    E1000_REG_WRITE(E1000_REG_TIPG, 0x0060200A);

    uint32_t tctl =
        E1000_TCTL_EN |
        E1000_TCTL_PSP |
        (0x0F << E1000_TCTL_CT_SHIFT) |
        (0x40 << E1000_TCTL_COLD_SHF);
    E1000_REG_WRITE(E1000_REG_TCTL, tctl);

    printf("[E1000 TX INIT]: complete  TBAL=0x%x  TCTL=0x%x\n", ring_phys, tctl);
}

// =============================================================================
// DEVICE RESET
// =============================================================================

static void e1000_reset(void)
{
    E1000_REG_WRITE(E1000_REG_IMC, 0xFFFFFFFF);
    (void)E1000_REG_READ(E1000_REG_ICR);

    uint32_t ctrl = E1000_REG_READ(E1000_REG_CTRL);
    E1000_REG_WRITE(E1000_REG_CTRL, ctrl | E1000_CTRL_RST);

    volatile int delay = 0;
    while (E1000_REG_READ(E1000_REG_CTRL) & E1000_CTRL_RST)
    {
        if (++delay > 100000)
            break;
    }

    E1000_REG_WRITE(E1000_REG_IMC, 0xFFFFFFFF);
    (void)E1000_REG_READ(E1000_REG_ICR);

    ctrl = E1000_REG_READ(E1000_REG_CTRL);
    E1000_REG_WRITE(E1000_REG_CTRL, ctrl | E1000_CTRL_SLU | E1000_CTRL_ASDE);

    printf("[E1000]: Reset complete  CTRL=0x%x\n",
           E1000_REG_READ(E1000_REG_CTRL));
}

// =============================================================================
// CHECKSUM (RFC 1071)
// =============================================================================

uint16_t internet_checksum(void *addr, int count)
{
    uint32_t sum = 0;
    uint16_t *ptr = (uint16_t *)addr;

    while (count > 1)
    {
        sum += *ptr++;
        count -= 2;
    }
    if (count > 0)
        sum += *(uint8_t *)ptr;

    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum);
}

// =============================================================================
// NETWORK STACK — ETHERNET (L2)
// =============================================================================

void ethernet_handle_packet(void *packet_data, uint16_t length)
{
    if (length < sizeof(struct eth_header))
        return;

    struct eth_header *eth = (struct eth_header *)packet_data;
    uint16_t etype = ntohs(eth->ethertype);
    uint8_t *b = (uint8_t *)packet_data;

    // printf("[ETH]: len=%u  ethertype=0x%x\n", length, etype);
    // printf("[ETH]: dst=%x:%x:%x:%x:%x:%x"
    //        "  src=%x:%x:%x:%x:%x:%x\n",
    //        b[0], b[1], b[2], b[3], b[4], b[5],
    //        b[6], b[7], b[8], b[9], b[10], b[11]);

    void *payload = (uint8_t *)packet_data + sizeof(struct eth_header);
    uint16_t plen = length - sizeof(struct eth_header);

    if (etype == ETH_TYPE_ARP)
        arp_handle_packet(payload, plen);
    else if (etype == ETH_TYPE_IPV4)
        ip_handle_packet(payload, plen);
    else
        printf("[ETH]: unknown ethertype 0x%04x — dropping\n", etype);
}

// =============================================================================
// NETWORK STACK — ARP
// =============================================================================

void arp_handle_packet(void *payload, uint16_t length)
{
    if (length < sizeof(struct arp_packet))
        return;

    struct arp_packet *arp = (struct arp_packet *)payload;

    // printf("[ARP]: hwtype=%u proto=0x%x op=%u"
    //        "  sender=%x:%x:%x:%x:%x:%x  target_ip=0x%x\n",
    //        ntohs(arp->hardware_type), ntohs(arp->protocol_type),
    //        ntohs(arp->operation),
    //        arp->sender_mac[0], arp->sender_mac[1], arp->sender_mac[2],
    //        arp->sender_mac[3], arp->sender_mac[4], arp->sender_mac[5],
    //        arp->target_ip);
    // printf("[ARP]: KERNEL_STATIC_IP=0x%x\n", KERNEL_STATIC_IP);

    if (ntohs(arp->hardware_type) != 1)
        return;
    if (ntohs(arp->protocol_type) != ETH_TYPE_IPV4)
        return;
    if (ntohs(arp->operation) != ARP_OP_REQUEST)
        return;
    if (arp->target_ip != KERNEL_STATIC_IP)
    {
        // printf("[ARP]: not for us (target_ip=0x%x)\n", arp->target_ip);
        return;
    }

    // printf("[ARP]: Request for our IP — building reply\n");

    uint8_t frame[sizeof(struct eth_header) + sizeof(struct arp_packet)];
    struct eth_header *rep_eth = (struct eth_header *)frame;
    struct arp_packet *rep_arp = (struct arp_packet *)(frame + sizeof(struct eth_header));

    for (int i = 0; i < 6; i++)
    {
        rep_eth->dest_mac[i] = arp->sender_mac[i];
        rep_eth->src_mac[i] = mac_address[i];
    }
    rep_eth->ethertype = htons(ETH_TYPE_ARP);

    rep_arp->hardware_type = htons(1);
    rep_arp->protocol_type = htons(ETH_TYPE_IPV4);
    rep_arp->hw_addr_len = 6;
    rep_arp->proto_addr_len = 4;
    rep_arp->operation = htons(ARP_OP_REPLY);
    for (int i = 0; i < 6; i++)
    {
        rep_arp->sender_mac[i] = mac_address[i];
        rep_arp->target_mac[i] = arp->sender_mac[i];
    }
    rep_arp->sender_ip = KERNEL_STATIC_IP;
    rep_arp->target_ip = arp->sender_ip;

    int ret = e1000_send_packet(frame, sizeof(frame));
    // printf("[ARP]: send_packet returned %d\n", ret);
}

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

// =============================================================================
// NETWORK STACK — ICMP
// =============================================================================

void icmp_handle_packet(void *payload, uint16_t length, struct ip_header *ip_hdr)
{
    if (length < sizeof(struct icmp_packet))
        return;

    struct icmp_packet *icmp = (struct icmp_packet *)payload;
    printf("[ICMP]: type=%u  code=%u  id=%u  seq=%u\n",
           icmp->type, icmp->code, ntohs(icmp->id), ntohs(icmp->sequence));

    if (icmp->type != 8)
        return; // Only Echo Request

    printf("[ICMP]: Echo Request building reply\n");

    uint16_t ip_total = ntohs(ip_hdr->total_length);
    uint16_t frame_size = sizeof(struct eth_header) + ip_total;

    if (frame_size > TX_BUFFER_SIZE)
    {
        printf("[ICMP]: reply too large (%u bytes) dropping\n", frame_size);
        return;
    }

    uint8_t reply[TX_BUFFER_SIZE];
    struct eth_header *rep_eth = (struct eth_header *)reply;
    struct ip_header *rep_ip = (struct ip_header *)(reply + sizeof(struct eth_header));
    struct icmp_packet *rep_icmp = (struct icmp_packet *)((uint8_t *)rep_ip + ((ip_hdr->version_ihl & 0x0F) * 4));

    // Step 1: mirror entire IP payload (header + ICMP + data)
    uint8_t *src = (uint8_t *)ip_hdr;
    uint8_t *dst = (uint8_t *)rep_ip;
    for (uint16_t i = 0; i < ip_total; i++)
        dst[i] = src[i];

    // Step 2: Ethernet header
    struct eth_header *orig_eth =
        (struct eth_header *)((uint8_t *)ip_hdr - sizeof(struct eth_header));
    for (int i = 0; i < 6; i++)
    {
        rep_eth->dest_mac[i] = orig_eth->src_mac[i];
        rep_eth->src_mac[i] = mac_address[i];
    }
    rep_eth->ethertype = htons(ETH_TYPE_IPV4);

    // Step 3: IPv4 fixups
    rep_ip->src_ip = KERNEL_STATIC_IP;
    rep_ip->dest_ip = ip_hdr->src_ip;
    rep_ip->time_to_live = 64;
    rep_ip->header_checksum = 0;
    rep_ip->header_checksum = internet_checksum(rep_ip,
                                                (ip_hdr->version_ihl & 0x0F) * 4);

    // Step 4: ICMP fixups
    rep_icmp->type = 0; // Echo Reply
    rep_icmp->code = 0;
    rep_icmp->checksum = 0;
    uint16_t icmp_len = ip_total - (uint16_t)((ip_hdr->version_ihl & 0x0F) * 4);
    rep_icmp->checksum = internet_checksum(rep_icmp, icmp_len);

    printf("[ICMP]: sending reply  frame_size=%u\n", frame_size);
    int ret = e1000_send_packet(reply, frame_size);
    printf("[ICMP]: send_packet returned %d\n", ret);
}

// =============================================================================
// DRIVER ENTRY POINT
// =============================================================================

void e1000_init(uint32_t phys_bar0, uint8_t irq_line)
{
    printf("[E1000]: Initializing Intel e1000  BAR0=0x%x  IRQ=%u\n",
           phys_bar0, irq_line);
    e1000_irq = irq_line;

    // Map 128 KiB of MMIO (32 pages) into a fixed higher-half virtual window.
    uint32_t virt_base = 0xFEBC0000;
    for (uint32_t i = 0; i < 32; i++)
        memMapPage(virt_base + (i * 0x1000),
                   phys_bar0 + (i * 0x1000),
                   PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
    e1000_mem_base = (volatile uint32_t *)virt_base;
    printf("[E1000]: MMIO mapped to virt=0x%x\n", virt_base);

    e1000_reset();
    e1000_fetch_mac();
    e1000_init_rx();
    e1000_init_tx();

    e1000_register_interrupt_handler();

    // Unmask RXT0 (packet received) and LSC (link status change).
    E1000_REG_WRITE(E1000_REG_IMS, E1000_IMS_RXT0 | E1000_IMS_TXDW | E1000_IMS_LSC);

    // Read IMS back as a sanity check, then clear any stale ICR.
    uint32_t ims = E1000_REG_READ(E1000_REG_IMS);
    (void)E1000_REG_READ(E1000_REG_ICR);

    uint8_t pic1 = inPortB(0x21);
    uint8_t pic2 = inPortB(0xA1);

    printf("[E1000]: IMS=0x%x  PIC1_mask=0x%x  PIC2_mask=0x%x\n",
           ims, pic1, pic2);
    printf("[E1000]: Driver online on IRQ %d\n", e1000_irq);

    udp_init();

    udp_bind(
        1234,
        udp_echo_service);
}

// =============================================================================
// POLL FALLBACK (useful when interrupts are not firing)
// =============================================================================

void e1000_poll_once(void)
{
    printf("[NETPOLL]: rx_current_idx=%d  status=0x%02x\n",
           rx_current_idx,
           (uint8_t)rx_ring[rx_current_idx].status);

    int found = 0;
    while (rx_ring[rx_current_idx].status & E1000_RXD_STAT_DD)
    {
        uint16_t len = rx_ring[rx_current_idx].length;
        uint8_t *buf = rx_buffers[rx_current_idx];

        printf("[NETPOLL]: slot=%d  len=%d"
               "  src=%02x:%02x:%02x:%02x:%02x:%02x"
               "  dst=%02x:%02x:%02x:%02x:%02x:%02x"
               "  etype=0x%02x%02x\n",
               rx_current_idx, len,
               buf[6], buf[7], buf[8], buf[9], buf[10], buf[11],
               buf[0], buf[1], buf[2], buf[3], buf[4], buf[5],
               buf[12], buf[13]);

        ethernet_handle_packet((void *)buf, len);

        rx_ring[rx_current_idx].status = 0;
        uint16_t done = rx_current_idx;
        rx_current_idx = (rx_current_idx + 1) % NUM_RX_DESCRIPTORS;
        E1000_REG_WRITE(E1000_REG_RDT, done);
        found++;
    }

    if (!found)
        printf("[NETPOLL]: Ring empty — no DD bits set\n");
}

// =============================================================================
// DEBUG HELPERS
// =============================================================================

// Fires IDT vector 0x2B in software.  Confirms IDT wiring without needing
// the physical NIC to assert an IRQ.
void debug_trigger_e1000_interrupt_soft(void)
{
    printf("[DEBUG]: Firing software INT 0x2B (IRQ 11)...\n");
    __asm__ volatile("int $0x2B");
}

// Writes the ICS register to make the NIC emulator (QEMU) assert IRQ 11.
// Confirms that the PIC, IRQ routing, and IDT are all wired correctly end-to-end.
void debug_trigger_e1000_via_nic(void)
{
    printf("[DEBUG]: Writing ICS (0xC8) with LSC|RXT0...\n");
    E1000_REG_WRITE(0x000C8, E1000_IMS_LSC | E1000_IMS_RXT0);
}