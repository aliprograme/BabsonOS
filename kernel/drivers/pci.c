#include "stdint.h"
#include "stdio.h"

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA 0xCFC

// Point these exactly to your updated util functions!
extern void outPortD(uint16_t port, uint32_t val);
extern uint32_t inPortD(uint16_t port);

/**
 * Reads a 32-bit doubleword from the PCI Configuration Space
 */
uint32_t pci_read_config_dword(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset)
{
    uint32_t address;
    uint32_t lbus = (uint32_t)bus;
    uint32_t lslot = (uint32_t)slot;
    uint32_t lfunc = (uint32_t)func;

    // Pack the parameters into the x86 standard configuration layout format
    address = (uint32_t)((lbus << 16) | (lslot << 11) |
                         (lfunc << 8) | (offset & 0xFC) | ((uint32_t)0x80000000));

    // Command the configuration address port using your 32-bit wrapper
    outPortD(PCI_CONFIG_ADDRESS, address);

    // Catch the resulting properties back from the data port using your 32-bit wrapper
    return inPortD(PCI_CONFIG_DATA);
}

// ... Rest of your pci_get_vendor_id, pci_get_device_id, and pci_scan_bus stay the same!
uint16_t pci_get_vendor_id(uint8_t bus, uint8_t slot, uint8_t func)
{
    uint32_t reg0 = pci_read_config_dword(bus, slot, func, 0);
    return (uint16_t)(reg0 & 0xFFFF);
}

uint16_t pci_get_device_id(uint8_t bus, uint8_t slot, uint8_t func)
{
    uint32_t reg0 = pci_read_config_dword(bus, slot, func, 0);
    return (uint16_t)((reg0 >> 16) & 0xFFFF);
}

// Standalone internal helper to log hex configurations on screen safely
static void print_hex_16(uint16_t val)
{
    char hex_str[7] = "0x0000";
    const char *hex_digits = "0123456789ABCDEF";
    hex_str[2] = hex_digits[(val >> 12) & 0x0F];
    hex_str[3] = hex_digits[(val >> 8) & 0x0F];
    hex_str[4] = hex_digits[(val >> 4) & 0x0F];
    hex_str[5] = hex_digits[val & 0x0F];
    printf(hex_str);
}

/**
 * Reads Base Address Register 0 (BAR0) for a device.
 * For the Intel e1000, BAR0 tells us where its Memory-Mapped I/O registers live.
 */
uint32_t pci_get_bar0(uint8_t bus, uint8_t slot, uint8_t func)
{
    // Offset 0x10 is the location of BAR0 in the PCI configuration space
    return pci_read_config_dword(bus, slot, func, 0x10);
}

/**
 * Reads the Interrupt Line allocated to the device from offset 0x3C.
 */
uint8_t pci_get_interrupt_line(uint8_t bus, uint8_t slot, uint8_t func)
{
    uint32_t reg = pci_read_config_dword(bus, slot, func, 0x3C);
    // The Interrupt Line is stored in the lowest byte (bits 7-0)
    return (uint8_t)(reg & 0xFF);
}

/**
 * Helper to print a full 32-bit hex address (useful for printing BARs)
 */
static void print_hex_32(uint32_t val)
{
    char hex_str[11] = "0x00000000";
    const char *hex_digits = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++)
    {
        hex_str[9 - i] = hex_digits[(val >> (i * 4)) & 0x0F];
    }
    printf(hex_str);
}

void pci_scan_bus(void)
{
    printf("[PCI]: Initializing hardware topology bus scanner...\n");

    for (uint32_t bus = 0; bus < 8; bus++)
    {
        for (uint8_t slot = 0; slot < 32; slot++)
        {
            uint16_t vendor = pci_get_vendor_id(bus, slot, 0);

            if (vendor == 0xFFFF)
                continue;

            uint16_t device = pci_get_device_id(bus, slot, 0);

            printf("Found PCI Device -> Vendor: ");
            print_hex_16(vendor);
            printf(" | Device: ");
            print_hex_16(device);
            printf("\n");

            // Handle our specific target card profile
            if (vendor == 0x8086 && device == 0x100E)
            {
                printf(" -> [MATCH]: Intel e1000 Gigabit NIC Identified!\n");

                // Fetch resource boundaries
                uint32_t bar0 = pci_get_bar0(bus, slot, 0);
                uint8_t irq = pci_get_interrupt_line(bus, slot, 0);

                // For memory-mapped spaces, bits 0-3 contain metadata flags.
                // We mask them off to find the pure physical base address!
                uint32_t mem_base = bar0 & 0xFFFFFFF0;

                printf("    [RESOURCE]: Physical MMIO Base (BAR0): ");
                print_hex_32(mem_base);
                printf("\n    [RESOURCE]: Allocated IRQ Line: ");

                // Simple inline number renderer for the IRQ line
                char irq_buf[4] = {0};
                if (irq < 10)
                {
                    irq_buf[0] = '0' + irq;
                }
                else
                {
                    irq_buf[0] = '0' + (irq / 10);
                    irq_buf[1] = '0' + (irq % 10);
                }
                printf(irq_buf);
                printf("\n");
                // Forward declaration of our new driver initialization routine
                extern void e1000_init(uint32_t phys_bar0, uint8_t irq_line);

                // Fire up the e1000 initialization pipeline!
                e1000_init(mem_base, irq);
            }
        }
    }
}