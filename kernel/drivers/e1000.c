#include "stdint.h"
#include "stdio.h"

// Define NULL explicitly since we are in a freestanding environment
#ifndef NULL
#define NULL ((void*)0)
#endif

// Kernel Virtual Memory Manager flags
#define PAGE_FLAG_PRESENT 0x1
#define PAGE_FLAG_WRITE   0x2

// Link your kernel's core paging utilities directly
extern void memMapPage(uint32_t virtualAddr, uint32_t physAddr, uint32_t flags);
extern void invalidate(uint32_t vaddr);

// The volatile memory-mapped base pointer for hardware register structures
static volatile uint32_t *e1000_mem_base = NULL;
static uint8_t e1000_irq = 0;

// Global storage layout for BabsonOS's network card MAC identity
static uint8_t mac_address[6] = {0};

/**
 * Macro definitions to safely read and write to the network card's MMIO registers
 */
#define E1000_REG_WRITE(offset, value) (*(volatile uint32_t *)((uint32_t)e1000_mem_base + (offset)) = (value))
#define E1000_REG_READ(offset)         (*(volatile uint32_t *)((uint32_t)e1000_mem_base + (offset)))

// Intel e1000 Core Register Offsets
#define E1000_REG_CTRL      0x00000   // Device Control Register
#define E1000_REG_STATUS    0x00008   // Device Status Register
#define E1000_REG_EERD      0x00014   // EEPROM Read Register
#define E1000_REG_ICR       0x000C0   // Interrupt Cause Read Register
#define E1000_REG_IMS       0x000D0   // Interrupt Mask Set Register
#define E1000_REG_IMC       0x000D8   // Interrupt Mask Clear Register

// Receive Register Offsets
#define E1000_REG_RBAL      0x02800   // Receive Descriptor Base Low
#define E1000_REG_RBAH      0x02804   // Receive Descriptor Base High
#define E1000_REG_RDLEN     0x02808   // Receive Descriptor Length
#define E1000_REG_RDH       0x02810   // Receive Descriptor Head
#define E1000_REG_RDT       0x02818   // Receive Descriptor Tail
#define E1000_REG_RCTL      0x00100   // Receive Control Register

// Transmit Register Offsets
#define E1000_REG_TBAL      0x03800   // Transmit Descriptor Base Low
#define E1000_REG_TBAH      0x03804   // Transmit Descriptor Base High
#define E1000_REG_TDLEN     0x03808   // Transmit Descriptor Length
#define E1000_REG_TDH       0x03810   // Transmit Descriptor Head
#define E1000_REG_TDT       0x03818   // Transmit Descriptor Tail
#define E1000_REG_TCTL      0x00400   // Transmit Control Register
#define E1000_REG_TIPG      0x00410   // Transmit Inter-Packet Gap

// Control Register Bit Fields
#define E1000_CTRL_ASDE     (1 << 5)  // Auto-Speed Detection Enable
#define E1000_CTRL_SLU      (1 << 6)  // Set Link Up Bit
#define E1000_CTRL_RST      (1 << 26) // Device Reset Bit

// Receive Control Bits
#define E1000_RCTL_EN       (1 << 1)  // Receiver Enable
#define E1000_RCTL_SBP      (1 << 2)  // Store Bad Packets
#define E1000_RCTL_BAM      (1 << 15) // Broadcast Accept Mode
#define E1000_RCTL_SZ_2048  0x00000000 // Buffer size 2048 bytes
#define E1000_RCTL_SECRC    (1 << 26) // Strip Ethernet CRC

// Transmit Control Bits
#define E1000_TCTL_EN       (1 << 1)  // Transmit Enable
#define E1000_TCTL_PSP      (1 << 3)  // Pad Short Packets
#define E1000_TCTL_CT_SHIFT 4         // Collision Threshold Shift
#define E1000_TCTL_COLD_SHF 12        // Collision Distance Shift

#define NUM_RX_DESCRIPTORS 128
#define NUM_TX_DESCRIPTORS 128
#define RX_BUFFER_SIZE     2048
#define TX_BUFFER_SIZE     2048

// Transmit Descriptor Command Bits
#define E1000_TXD_CMD_EOP    (1 << 0)  // End of Packet
#define E1000_TXD_CMD_IFCS   (1 << 1)  // Insert FCS (CRC)
#define E1000_TXD_CMD_RS     (1 << 3)  // Report Status (tells hardware to set DD bit when done)

// Transmit Descriptor Status Bits
#define E1000_TXD_STAT_DD    0x01      // Descriptor Done

/**
 * Intel e1000 Receive Descriptor Structural Layout (Exactly 16 bytes)
 */
struct e1000_rx_desc {
    uint64_t buffer_addr; // Physical address of the data buffer page
    uint16_t length;      // Length of data packet transferred to memory
    uint16_t checksum;    // Packet checksum
    uint8_t  status;      // Descriptor Status
    uint8_t  errors;      // Hardware error flags
    uint16_t special;     // VLAN tci storage tracking
} __attribute__((packed));

/**
 * Intel e1000 Transmit Descriptor Structural Layout (Exactly 16 bytes)
 */
struct e1000_tx_desc {
    uint64_t buffer_addr; // Physical address of the outbound data buffer page
    uint16_t length;      // Length of data packet to transmit
    uint8_t  cso;         // Checksum offset
    uint8_t  cmd;         // Transmit Command flags (e.g., EOP - End of Packet)
    uint8_t  status;      // Descriptor Status
    uint8_t  css;         // Checksum start field
    uint16_t special;     // Special tracking metadata
} __attribute__((packed));

// Ring tracking structures
static struct e1000_rx_desc *rx_ring = NULL;
static struct e1000_tx_desc *tx_ring = NULL;

// Virtual pointer memory mirrors to easily modify packet data inside kernel space
static uint8_t *rx_buffers[NUM_RX_DESCRIPTORS];
static uint8_t *tx_buffers[NUM_TX_DESCRIPTORS];

// Index trackers
static uint16_t rx_current_idx = 0;
static uint16_t tx_current_idx = 0;

// Internal external reference to fetch contiguous blocks from your PMM
extern uint32_t pmmAllocPageFrame(void);
extern void *memset(void *str, int c, size_t n);

// Receive Descriptor Status Bit Fields
#define E1000_RXD_STAT_DD    (1 << 0)  // Descriptor Done (Hardware filled it)
#define E1000_RXD_STAT_EOP   (1 << 1)  // End of Packet

/**
 * Transmits a raw network frame over the wire using the TX DMA ring
 * Returns 0 on success, -1 if the transmit ring is full
 */
int e1000_send_packet(const void *packet_data, uint16_t length) {
    if (length > TX_BUFFER_SIZE) {
        printf("[E1000 TX ERROR]: Packet length exceeds maximum buffer size!\n");
        return -1;
    }

    // 1. Fetch the current tail slot index the hardware is waiting for us to populate
    uint16_t current_idx = tx_current_idx;

    // 2. [Optional but Safe]: Check if the slot is currently busy/untransmitted
    // On first boot, status is 0, but after a wrap-around, we must check for the DD bit.
    if ((tx_ring[current_idx].cmd & E1000_TXD_CMD_RS) && !(tx_ring[current_idx].status & E1000_TXD_STAT_DD)) {
        printf("[E1000 TX ERROR]: Transmit ring is full, hardware is lagging behind!\n");
        return -1;
    }

    // 3. Copy the packet payload directly into our pre-allocated virtual DMA memory buffer area
    // Using a simple volatile byte copy loop to remain completely standalone/freestanding
    volatile uint8_t *dest_buf = tx_buffers[current_idx];
    const uint8_t *src_buf = (const uint8_t *)packet_data;
    for (uint16_t i = 0; i < length; i++) {
        dest_buf[i] = src_buf[i];
    }

    // 4. Configure the hardware descriptor fields
    tx_ring[current_idx].length = length;
    tx_ring[current_idx].status = 0; // Clear old status flags
    
    // Command the hardware: This is the End of Packet (EOP), auto-insert the CRC Checksum (IFCS),
    // and report back status (RS) when completely shifted onto the wire.
    tx_ring[current_idx].cmd = (E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS);

    // 5. Advance our local ring track pointer (wrapping around if it hits the limit)
    tx_current_idx = (current_idx + 1) % NUM_TX_DESCRIPTORS;

    // 6. Update the hardware Tail register to notify the e1000 engine to begin DMA extraction
    E1000_REG_WRITE(E1000_REG_TDT, tx_current_idx);

    return 0; // Success
}

/**
 * Polls the receive ring for an incoming network packet
 * Copies data into 'buffer' up to 'max_len' bytes
 * Returns the size of the packet received, or 0 if no packet is available
 */
uint16_t e1000_recv_packet(void *buffer, uint16_t max_len) {
    uint16_t current_idx = rx_current_idx;

    // 1. Check if the hardware has marked this descriptor as "Done"
    if (!(rx_ring[current_idx].status & E1000_RXD_STAT_DD)) {
        return 0; // No packet available right now
    }

    // 2. Extract packet metrics
    uint16_t packet_len = rx_ring[current_idx].length;
    
    // Sanity check to protect kernel memory boundaries
    if (packet_len > max_len) {
        packet_len = max_len;
    }

    // 3. Copy the data payload from our DMA memory slot into the target kernel buffer
    volatile uint8_t *src_buf = rx_buffers[current_idx];
    uint8_t *dest_buf = (uint8_t *)buffer;
    for (uint16_t i = 0; i < packet_len; i++) {
        dest_buf[i] = src_buf[i];
    }

    // 4. Clear the status flags so the descriptor is clean for its next hardware reuse cycle
    rx_ring[current_idx].status = 0;

    // 5. Update our internal software track pointer index
    rx_current_idx = (current_idx + 1) % NUM_RX_DESCRIPTORS;

    // 6. Update the hardware Receive Descriptor Tail (RDT) register.
    // This lets the card know this specific slot is open again for incoming data.
    // Note: We set it to the index *behind* the current one to maintain the ring boundary.
    E1000_REG_WRITE(E1000_REG_RDT, current_idx);

    return packet_len;
}

/**
 * Simple debug monitor to call from your kernel loop or shell task
 */
void e1000_poll_monitor(void) {
    uint8_t incoming_frame[2048];
    uint16_t size = e1000_recv_packet(incoming_frame, 2048);

    if (size > 0) {
        printf("[E1000 RX]: Received a raw frame! Size: ");
        
        // Print size using an inline string renderer if needed, or simple feedback
        char size_str[16];
        int i = 0;
        uint16_t temp = size;
        if (temp == 0) size_str[i++] = '0';
        while (temp > 0) {
            size_str[i++] = (temp % 10) + '0';
            temp /= 10;
        }
        // Reverse print
        while(i > 0) {
            char c[2] = {size_str[--i], 0};
            printf(c);
        }
        printf(" bytes.\n");

        // Print Destination MAC (First 6 bytes)
        printf(" -> Dest MAC: ");
        const char *hex_digits = "0123456789ABCDEF";
        for (int k = 0; k < 6; k++) {
            char hex[3] = { hex_digits[(incoming_frame[k] >> 4) & 0x0F], hex_digits[incoming_frame[k] & 0x0F], 0 };
            printf(hex);
            if (k < 5) printf(":");
        }
        printf("\n");
    }
}
/**
 * Reads a 16-bit word out of the Intel e1000 non-volatile EEPROM storage
 */
uint16_t e1000_eeprom_read(uint32_t address) {
    uint32_t eerd = 0;
    
    // Pack the target address into bits 15-8 and set bit 0 (Start Read Command)
    E1000_REG_WRITE(E1000_REG_EERD, (address << 8) | 0x01);
    
    // Poll bit 4 (Done status flag) waiting for the read operation to complete
    volatile int timeout = 0;
    while (!((eerd = E1000_REG_READ(E1000_REG_EERD)) & 0x10)) {
        timeout++;
        if (timeout > 100000) {
            printf("[E1000]: EEPROM Read Timeout!\n");
            return 0;
        }
    }
    
    // The requested 16-bit word is stored in the upper half of the register (bits 31-16)
    return (uint16_t)(eerd >> 16);
}

/**
 * Fetches the 6-byte hardware MAC address from the EEPROM
 */
void e1000_fetch_mac(void) {
    uint16_t temp = 0;
    
    // Read Word 0 (Bytes 0 and 1)
    temp = e1000_eeprom_read(0);
    mac_address[0] = (uint8_t)(temp & 0xFF);
    mac_address[1] = (uint8_t)(temp >> 8);
    
    // Read Word 1 (Bytes 2 and 3)
    temp = e1000_eeprom_read(1);
    mac_address[2] = (uint8_t)(temp & 0xFF);
    mac_address[3] = (uint8_t)(temp >> 8);
    
    // Read Word 2 (Bytes 4 and 5)
    temp = e1000_eeprom_read(2);
    mac_address[4] = (uint8_t)(temp & 0xFF);
    mac_address[5] = (uint8_t)(temp >> 8);
    
    printf("[E1000]: Hardware MAC Address Loaded -> ");
    
    // Inline hex renderer for the MAC format
    const char *hex_digits = "0123456789ABCDEF";
    for(int i = 0; i < 6; i++) {
        char byte_hex[3] = {0};
        byte_hex[0] = hex_digits[(mac_address[i] >> 4) & 0x0F];
        byte_hex[1] = hex_digits[mac_address[i] & 0x0F];
        printf(byte_hex);
        if(i < 5) printf(":");
    }
    printf("\n");
}

/**
 * Sets up physical DMA structures for inbound network traffic
 */
static void e1000_init_rx(void) {
    printf("[E1000]: Allocating memory footprints for RX Descriptor Ring...\n");
    
    // 1. Allocate a physical page for the 128 descriptors 
    uint32_t rx_ring_phys = pmmAllocPageFrame();
    uint32_t rx_ring_virt = rx_ring_phys; 
    
    // Map the descriptor frame page
    memMapPage(rx_ring_virt, rx_ring_phys, PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
    rx_ring = (struct e1000_rx_desc *)rx_ring_virt;
    memset(rx_ring, 0, NUM_RX_DESCRIPTORS * sizeof(struct e1000_rx_desc));
    
    printf("[E1000]: Allocating data payload buffers for DMA access...\n");
    
    // 2. Populate each descriptor with a dedicated 2048-byte physical packet landing zone
    for (int i = 0; i < NUM_RX_DESCRIPTORS; i++) {
        uint32_t buffer_phys = pmmAllocPageFrame();
        uint32_t buffer_virt = buffer_phys;
        
        memMapPage(buffer_virt, buffer_phys, PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
        
        rx_buffers[i] = (uint8_t *)buffer_virt;
        rx_ring[i].buffer_addr = (uint64_t)buffer_phys;
        rx_ring[i].status = 0; 
    }
    
    printf("[E1000]: Writing parameters to hardware configuration registers...\n");
    
    // 3. Inform the card of our array's physical address footprint
    E1000_REG_WRITE(E1000_REG_RBAL, rx_ring_phys);
    E1000_REG_WRITE(E1000_REG_RBAH, 0);
    E1000_REG_WRITE(E1000_REG_RDLEN, NUM_RX_DESCRIPTORS * sizeof(struct e1000_rx_desc));
    
    // 4. Initialize Head and Tail markers
    E1000_REG_WRITE(E1000_REG_RDH, 0);
    E1000_REG_WRITE(E1000_REG_RDT, NUM_RX_DESCRIPTORS - 1);
    
    rx_current_idx = 0;
    
    // 5. Fire up the Receive Engine! Enable the receiver, accept broadcasts, and strip CRC.
    E1000_REG_WRITE(E1000_REG_RCTL, E1000_RCTL_EN | E1000_RCTL_SBP | E1000_RCTL_BAM | E1000_RCTL_SECRC | E1000_RCTL_SZ_2048);
    
    printf("[E1000]: Receive engine successfully armed and listening.\n");
}

/**
 * Sets up physical DMA structures for outbound network traffic
 */
static void e1000_init_tx(void) {
    printf("[E1000]: Allocating memory footprints for TX Descriptor Ring...\n");
    
    // 1. Allocate a physical page frame for the Transmit descriptors ring
    uint32_t tx_ring_phys = pmmAllocPageFrame();
    uint32_t tx_ring_virt = tx_ring_phys;
    
    memMapPage(tx_ring_virt, tx_ring_phys, PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
    tx_ring = (struct e1000_tx_desc *)tx_ring_virt;
    memset(tx_ring, 0, NUM_TX_DESCRIPTORS * sizeof(struct e1000_tx_desc));
    
    printf("[E1000]: Allocating outbound buffers for TX DMA data paths...\n");
    
    // 2. Allocate the data payload containers for outbound frames
    for (int i = 0; i < NUM_TX_DESCRIPTORS; i++) {
        uint32_t buffer_phys = pmmAllocPageFrame();
        uint32_t buffer_virt = buffer_phys;
        
        memMapPage(buffer_virt, buffer_phys, PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
        
        tx_buffers[i] = (uint8_t *)buffer_virt;
        tx_ring[i].buffer_addr = (uint64_t)buffer_phys;
        tx_ring[i].status = 0;
        tx_ring[i].cmd = 0;
    }
    
    printf("[E1000]: Configuring Transmit base configurations to MMIO registers...\n");
    
    // 3. Point the hardware base address pointers to our physical TX ring boundary
    E1000_REG_WRITE(E1000_REG_TBAL, tx_ring_phys);
    E1000_REG_WRITE(E1000_REG_TBAH, 0);
    E1000_REG_WRITE(E1000_REG_TDLEN, NUM_TX_DESCRIPTORS * sizeof(struct e1000_tx_desc));
    
    // 4. Zero out the Head and Tail tracking points
    E1000_REG_WRITE(E1000_REG_TDH, 0);
    E1000_REG_WRITE(E1000_REG_TDT, 0);
    
    tx_current_idx = 0;
    
    // 5. Establish the standard IEEE 802.3 Inter-Packet Gap parameters (IPG)
    // Values derived from standard hardware datasheets for 10/100/1000 backplanes
    E1000_REG_WRITE(E1000_REG_TIPG, 0x0060200A);
    
    // 6. Turn on Transmit Control options: Enable transmission (EN) and pad short packets (PSP)
    // Configure default Collision Threshold (0xF) and Collision Distance (0x40)
    uint32_t tctl = E1000_TCTL_EN | E1000_TCTL_PSP |
                    (0x0F << E1000_TCTL_CT_SHIFT) |
                    (0x40 << E1000_TCTL_COLD_SHF);
                    
    E1000_REG_WRITE(E1000_REG_TCTL, tctl);
    
    printf("[E1000]: Transmit engine successfully initialized and ready.\n");
}

/**
 * Resets the e1000 hardware channels safely
 */
static void e1000_reset(void) {
    printf("[E1000]: Masking device interrupts for hardware reset...\n");
    
    // 1. Disable all interrupts by writing 0xFFFFFFFF to the Interrupt Mask Clear register
    E1000_REG_WRITE(E1000_REG_IMC, 0xFFFFFFFF);
    
    // 2. Clear existing interrupt status flags by reading the Cause register
    (void)E1000_REG_READ(E1000_REG_ICR);
    
    printf("[E1000]: Issuing global hardware reset command bit...\n");
    
    // 3. Read current Control register state, set the Reset (RST) bit, and write it back
    uint32_t ctrl = E1000_REG_READ(E1000_REG_CTRL);
    E1000_REG_WRITE(E1000_REG_CTRL, ctrl | E1000_CTRL_RST);
    
    // 4. Wait for the hardware to clear the RST bit (indicating reset completion)
    volatile int delay = 0;
    while (E1000_REG_READ(E1000_REG_CTRL) & E1000_CTRL_RST) {
        delay++;
        if (delay > 100000) {
            printf("[E1000]: Warning - Hardware reset bit timed out!\n");
            break;
        }
    }
    
    printf("[E1000]: Hardware reset completed. Configuring link parameters...\n");
    
    // 5. Re-disable interrupts (some cards re-enable defaults after a reset)
    E1000_REG_WRITE(E1000_REG_IMC, 0xFFFFFFFF);
    (void)E1000_REG_READ(E1000_REG_ICR);
    
    // 6. Force Set Link Up (SLU) and Auto-Speed Detection (ASDE) to establish the network link
    ctrl = E1000_REG_READ(E1000_REG_CTRL);
    E1000_REG_WRITE(E1000_REG_CTRL, ctrl | E1000_CTRL_SLU | E1000_CTRL_ASDE);
}

/**
 * Main initialization entry point called by the PCI scanner
 */
void e1000_init(uint32_t phys_bar0, uint8_t irq_line) {
    printf("[E1000]: Initializing Intel Gigabit Network Controller...\n");
    
    // Save the IRQ line for the upcoming IDT handling step
    e1000_irq = irq_line;
    
    // 0xFEBC0000 matches your read physical base area cleanly
    uint32_t virt_base = 0xFEBC0000; 
    printf("[E1000]: Mapping 128KB MMIO register space (32 Virtual Pages)...\n");
    
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t current_phys = phys_bar0 + (i * 0x1000);
        uint32_t current_virt = virt_base + (i * 0x1000);
        memMapPage(current_virt, current_phys, PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE);
    }
    
    e1000_mem_base = (volatile uint32_t *)virt_base;
    printf("[E1000]: Hardware registers successfully virtualized to 0xFEBC0000\n");
    
    // Silence unused variable warning elegantly
    (void)e1000_irq;

    // Fire off the hardware configuration reset sequence
    e1000_reset();
    
    // Read the Device Status Register again to verify post-reset state
    uint32_t status = E1000_REG_READ(E1000_REG_STATUS);
    
    printf("[E1000]: Post-Reset Hardware Status Register: 0x");
    const char *hex_digits = "0123456789ABCDEF";
    char status_hex[9] = {0};
    for(int i = 7; i >= 0; i--) {
        status_hex[7 - i] = hex_digits[(status >> (i * 4)) & 0x0F];
    }
    printf(status_hex);
    printf("\n");

    if (status & (1 << 1)) {
        printf("[E1000]: Hardware Status Verification -> LINK IS UP!\n");
    } else {
        printf("[E1000]: Hardware Status Verification -> LINK IS DOWN.\n");
    }

    // Read and print out the MAC Address
    e1000_fetch_mac();
    
    // Initialize the Ring Buffer Pipelines for DMA Operations
    e1000_init_rx();
    e1000_init_tx();
    
    printf("[E1000]: Base driver structures successfully online!\n");

    printf("[E1000]: Sending raw test broadcast frame...\n");
    
    // Construct a basic 64-byte dummy Ethernet frame
    // Destination: Broadcast (FF:FF:FF:FF:FF:FF)
    // Source: Your card's MAC address (52:54:00:12:34:56)
    // Type: 0x0800 (IPv4 dummy header placeholder)
    uint8_t test_frame[64];
    for(int i = 0; i < 6; i++)  test_frame[i] = 0xFF;             // Dest
    for(int i = 0; i < 6; i++)  test_frame[i+6] = mac_address[i]; // Source
    test_frame[12] = 0x08; test_frame[13] = 0x00;                 // Type
    for(int i = 14; i < 64; i++) test_frame[i] = 0xAB;            // Dummy Payload data

    if (e1000_send_packet(test_frame, 64) == 0) {
        printf("[E1000]: Test frame injected into the ring successfully!\n");
    }
}