#include "e1000.h"
#include "ethernet.h"
#include "stdint.h"
#include "stdio.h"
#include "idt.h"
#include "memory.h"

// =============================================================================
// DRIVER-GLOBAL STATE (definitions)
// =============================================================================

volatile uint32_t *e1000_mem_base = NULL;
uint8_t  e1000_irq = 0;
uint8_t  mac_address[6] = {0};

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
        printf("[E1000 TX]: packet too large (%u)\n", length);
        return -1;
    }

    uint16_t idx = tx_current_idx;

    if (!(tx_ring[idx].status & E1000_TXD_STAT_DD))
    {
        printf("[E1000 TX]: descriptor %u busy\n", idx);
        return -1;
    }

    volatile uint8_t *dst = tx_buffers[idx];
    const uint8_t *src = (const uint8_t *)packet_data;

    for (uint16_t i = 0; i < length; i++)
        dst[i] = src[i];

    tx_ring[idx].length = length;
    tx_ring[idx].cmd =
        E1000_TXD_CMD_EOP |
        E1000_TXD_CMD_IFCS |
        E1000_TXD_CMD_RS;

    tx_ring[idx].status = 0;

    __asm__ volatile("" ::: "memory");
    __asm__ volatile("sfence" ::: "memory");

    uint16_t next = (idx + 1) % NUM_TX_DESCRIPTORS;
    tx_current_idx = next;
    E1000_REG_WRITE(E1000_REG_TDT, next);

    return 0;
}

// =============================================================================
// INTERRUPT SERVICE ROUTINE
// =============================================================================

static void e1000_handle_interrupt(struct InterruptRegisters *regs)
{
    (void)regs;

    uint32_t icr = E1000_REG_READ(E1000_REG_ICR);

    if (icr == 0)
    {
        printf("[E1000]: Spurious interrupt\n");
        return;
    }

    if (icr & E1000_IMS_LSC)
        printf("[E1000]: Link status change\n");

    // if (icr & E1000_IMS_TXDW)
    //     printf("[E1000]: TX completion interrupt\n");

    if (icr & E1000_IMS_RXT0) // New packet received
    {
        while (rx_ring[rx_current_idx].status & E1000_RXD_STAT_DD) // Process all received packets in the ring
        {
            uint16_t len = rx_ring[rx_current_idx].length;
            ethernet_handle_packet((void *)rx_buffers[rx_current_idx], len);
            rx_ring[rx_current_idx].status = 0;
            uint16_t done = rx_current_idx;
            rx_current_idx = (rx_current_idx + 1) % NUM_RX_DESCRIPTORS;
            E1000_REG_WRITE(E1000_REG_RDT, done);
        }
    }
}

static void e1000_register_interrupt_handler(void)
{
    printf("[E1000]: Registering IRQ %d handler\n", e1000_irq);
    irq_install_handler(e1000_irq, e1000_handle_interrupt);
    printf("[E1000]: IRQ handler installed\n");
}

// =============================================================================
// EEPROM + MAC ADDRESS
// =============================================================================

static uint16_t e1000_eeprom_read(uint32_t address)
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

static void e1000_fetch_mac(void)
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

static void e1000_init_rx(void)
{
    uint32_t ring_phys = pmmAllocPageFrame();
    uint32_t ring_virt = 0xC03A0000;

    memMapPage(ring_virt, ring_phys, PAGE_FLAG_DMA_NOCACHE);
    rx_ring = (volatile struct e1000_rx_desc *)ring_virt;
    memset((void *)rx_ring, 0, NUM_RX_DESCRIPTORS * sizeof(struct e1000_rx_desc));

    uint32_t buf_virt_base = 0xC0400000;

    for (int i = 0; i < NUM_RX_DESCRIPTORS; i++)
    {
        uint32_t buf_phys = pmmAllocPageFrame();
        uint32_t buf_virt = buf_virt_base + (i * RX_BUF_PAGE_STRIDE);
        memMapPage(buf_virt, buf_phys, PAGE_FLAG_DMA_NOCACHE);

        rx_buffers[i] = (uint8_t *)buf_virt;
        rx_ring[i].buffer_addr = (uint64_t)buf_phys;
        rx_ring[i].status = 0;
    }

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

    printf("[E1000 RX INIT]: complete  ring_phys=0x%x , ring_virt=0x%x , buf_virt_base=0x%x\n", ring_phys, ring_virt, buf_virt_base);
}

// =============================================================================
// TX RING INIT
// =============================================================================

static void e1000_init_tx(void)
{
    uint32_t ring_phys = pmmAllocPageFrame();
    uint32_t ring_virt = 0xC03B0000;

    memMapPage(ring_virt, ring_phys, PAGE_FLAG_DMA_NOCACHE);
    tx_ring = (volatile struct e1000_tx_desc *)ring_virt;
    memset((void *)tx_ring, 0, NUM_TX_DESCRIPTORS * sizeof(struct e1000_tx_desc));

    uint32_t buf_virt_base = 0xC0500000;

    for (int i = 0; i < NUM_TX_DESCRIPTORS; i++)
    {
        uint32_t buf_phys = pmmAllocPageFrame();
        uint32_t buf_virt = buf_virt_base + (i * TX_BUF_PAGE_STRIDE);
        memMapPage(buf_virt, buf_phys, PAGE_FLAG_DMA_NOCACHE);

        tx_buffers[i] = (uint8_t *)buf_virt;
        memset(tx_buffers[i], 0, TX_BUFFER_SIZE);

        tx_ring[i].buffer_addr = (uint64_t)buf_phys;
        tx_ring[i].length = 0;
        tx_ring[i].cso = 0;
        tx_ring[i].css = 0;
        tx_ring[i].special = 0;
        tx_ring[i].cmd = 0;
        tx_ring[i].status = E1000_TXD_STAT_DD;
    }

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

    printf("[E1000 TX INIT]: complete  ring_phys=0x%x , ring_virt=0x%x , buf_virt_base=0x%x\n", ring_phys, ring_virt, buf_virt_base);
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
    printf("[E1000]: Reset complete\n");
}

// =============================================================================
// CHECKSUM (RFC 1071) — shared utility
// =============================================================================

uint16_t internet_checksum(void *addr, int count)
{
    uint32_t sum = 0;
    uint16_t *ptr = (uint16_t *)addr; // Process data in 16-bit chunks

    while (count > 1)
    {
        sum += *ptr++; // Add 16 bits to sum and move to next
        count -= 2; // Decrease count by 2 bytes (16 bits)
    }
    if (count > 0) // If there's a remaining byte, add it as well (treat as big-endian)
        sum += *(uint8_t *)ptr; // Add the last byte (if any) to the sum

    while (sum >> 16) // Fold 32-bit sum to 16 bits by adding carrys back into sum
        sum = (sum & 0xFFFF) + (sum >> 16); // Add carry back into sum (while there's still a carry) 
    return (uint16_t)(~sum); // One's complement of the final sum
}

// =============================================================================
// DRIVER ENTRY POINT
// =============================================================================

void e1000_init(uint32_t phys_bar0, uint8_t irq_line)
{
    printf("[E1000]: init  BAR0=0x%x  IRQ=%u\n", phys_bar0, irq_line);
    e1000_irq = irq_line;

    uint32_t virt_base = 0xFEBC0000;
    for (uint32_t i = 0; i < 32; i++)
        memMapPage(virt_base + (i * 0x1000),
                   phys_bar0 + (i * 0x1000),
                   PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
    e1000_mem_base = (volatile uint32_t *)virt_base;

    e1000_reset();
    e1000_fetch_mac();
    e1000_init_rx();
    e1000_init_tx();

    e1000_register_interrupt_handler();

    E1000_REG_WRITE(E1000_REG_IMS, E1000_IMS_RXT0 | E1000_IMS_TXDW | E1000_IMS_LSC);
    (void)E1000_REG_READ(E1000_REG_ICR);

    printf("[E1000]: driver online on IRQ %d\n", e1000_irq);
}