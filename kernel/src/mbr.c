#include "mbr.h"
#include "dev.h"
#include "stdio.h"
#include "kmalloc.h"
#include "util.h"

// Thin abstraction wrapper for logical partitions
typedef struct
{
    block_device_t base;        // Must be first so we can safely cast pointers
    block_device_t *master_dev; // Pointer back to the raw physical device (/dev/hda)
    uint32_t start_lba;         // The true absolute sector where this slice begins
    uint32_t total_sectors;     // Total size boundary protection
} partition_device_t;

/**
 * Handles interception and LBA translation for partition reading
 */
static bool partition_read(block_device_t *dev, uint32_t lba, uint32_t count, void *buf)
{
    partition_device_t *part = (partition_device_t *)dev;

    if (lba + count > part->total_sectors)
    {
        printf("[MBR]: Partition Bound Error: Read request out of bounds!\n");
        return false;
    }

    return part->master_dev->read(part->master_dev, part->start_lba + lba, count, buf);
}

/**
 * Handles interception and LBA translation for partition writing
 */
static bool partition_write(block_device_t *dev, uint32_t lba, uint32_t count, const void *buf)
{
    partition_device_t *part = (partition_device_t *)dev;

    if (lba + count > part->total_sectors)
    {
        printf("[MBR]: Partition Bound Error: Write request out of bounds!\n");
        return false;
    }

    return part->master_dev->write(part->master_dev, part->start_lba + lba, count, buf);
}

/**
 * Parses the MBR table at Sector 0 and instantiates sub-devices in the VFS
 */
void block_scan_partitions(block_device_t *master_dev, const char *master_name)
{
    uint8_t sector_buf[512];

    if (!master_dev || !master_dev->read)
    {
        printf("MBR Scan: Invalid master block device passed.\n");
        return;
    }

    if (!master_dev->read(master_dev, 0, 1, sector_buf))
    {
        printf("MBR Scan: Failed to read Sector 0 on %s\n", master_name);
        return;
    }

    boot_sector_t *mbr = (boot_sector_t *)sector_buf;

    if (mbr->signature != 0xAA55)
    {
        printf("MBR Scan: %s has no valid partition table signature (Got 0x%04X)\n",
               master_name, mbr->signature);
        return;
    }
    // In mbr.c -> block_scan_partitions()
    if (mbr->signature != 0xAA55)
    {
        printf("MBR Scan: %s has no valid signature. Got: 0x%x\n", master_name, (uint32_t)mbr->signature);
        return;
    }
    

    for (int i = 0; i < 4; i++)
    {
        mbr_partition_t *part = &mbr->partitions[i];

        if (part->sector_count == 0 || part->sys_id == 0)
        {
            continue;
        }

        // And fix the partition type print further down:
        // printf("Found Partition %s%d: Type 0x%x, Start LBA %u\n", master_name, i + 1, (uint32_t)part->sys_id,part->start_lba);

        partition_device_t *part_dev = kmalloc(sizeof(partition_device_t));
        if (!part_dev)
        {
            printf("MBR Scan: Allocation error for sub-device metadata block.\n");
            continue;
        }
        memset(part_dev, 0, sizeof(partition_device_t));

        part_dev->base.sector_size = master_dev->sector_size;
        part_dev->base.read = partition_read;
        part_dev->base.write = partition_write;

        part_dev->master_dev = master_dev;
        part_dev->start_lba = part->start_lba;
        part_dev->total_sectors = part->sector_count;

        // Manually build string names ("hda" + partition index) without relying on sprintf
        char part_name[32];
        strcpy(part_name, master_name);

        // Since i is 0 to 3, i + 1 is always a single digit character ('1', '2', '3', '4')
        uint32_t len = strlen(part_name);
        part_name[len] = (char)('0' + (i + 1));
        part_name[len + 1] = '\0';

        // Dispatches the partition wrapper node securely into the dynamic DevFS array
        vfs_register_block_device(part_name, &part_dev->base);
    }
}