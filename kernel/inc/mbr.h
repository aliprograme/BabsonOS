#ifndef MBR_H
#define MBR_H

#include "stdint.h"
#include "block.h"

// Individual MBR Partition Entry (16 bytes)
typedef struct __attribute__((packed)) {
    uint8_t  bootable;        // 0x80 = active/bootable, 0x00 = inactive
    uint8_t  start_chs[3];    // Cylinder-Head-Sector address of start (legacy)
    uint8_t  sys_id;          // Partition type (e.g., 0x83 for Native Linux/EXT2)
    uint8_t  end_chs[3];      // Cylinder-Head-Sector address of end (legacy)
    uint32_t start_lba;       // Absolute Starting Sector (LBA)
    uint32_t sector_count;    // Total number of sectors in partition
} mbr_partition_t;

// Full Sector 0 Structure (512 bytes)
typedef struct __attribute__((packed)) {
    uint8_t          boot_code[446];   // MBR Bootstrap code space
    mbr_partition_t  partitions[4];    // 4 Primary Partition slots
    uint16_t         signature;        // Valid MBR Magic: 0xAA55
} boot_sector_t;

// Main entry point to scan a storage device for partitions
void block_scan_partitions(block_device_t *master_dev, const char *master_name);

#endif // MBR_H