#include "ata.h"
#include "util.h"
#include "block.h"
#include "stdio.h"

static block_device_t ata_device;

block_device_t *ata_get_device()
{
    return &ata_device;
}

static void ata_wait_ready(void) {
    while (inPortB(ATA_STATUS) & ATA_STATUS_BSY);
}

static void ata_wait_drq(void) {
    while (!(inPortB(ATA_STATUS) & ATA_STATUS_DRQ));
}

static bool ata_block_read(block_device_t *dev, uint32_t lba, uint32_t sector_count, void *buffer)
{
    (void)dev;
    return ata_read_sectors(lba, sector_count, buffer) == 0;
}

static bool ata_block_write(block_device_t *dev,uint32_t lba,uint32_t sector_count,const void *buffer)
{
    (void)dev;
    (void)lba;
    (void)sector_count;
    (void)buffer;
    return false;
}

int ata_read_sectors(uint32_t lba, uint8_t sector_count, uint8_t *target_buffer) {
    ata_wait_ready();
    printf("[DEBUG] : block read LBA=%d count=%d\n", lba, sector_count);

    // Select master drive and send bits 24-27 of LBA
    outPortB(ATA_DRIVE_SEL, 0xE0 | ((lba >> 24) & 0x0F));
    
    // Send sector count and rest of the LBA bytes
    outPortB(ATA_SECTOR_CNT, sector_count);
    outPortB(ATA_LBA_LOW,  (uint8_t)(lba & 0xFF));
    outPortB(ATA_LBA_MID,  (uint8_t)((lba >> 8) & 0xFF));
    outPortB(ATA_LBA_HIGH, (uint8_t)((lba >> 16) & 0xFF));
    
    // Issue the read command
    outPortB(ATA_COMMAND, ATA_CMD_READ);

    uint16_t *buf16 = (uint16_t *)target_buffer;

    for (int s = 0; s < sector_count; s++) {
        ata_wait_ready();
        ata_wait_drq();

        // Read 256 16-bit words (512 bytes) from the ATA data port
        inPortw(ATA_DATA, buf16, 256);
        buf16 += 256;
    }

    return 0;
}

void ata_init()
{
    strcpy(ata_device.name, "hda");
    ata_device.sector_size = 512;
    ata_device.total_sectors = 0;
    ata_device.read = ata_block_read;
    ata_device.write = ata_block_write;
    ata_device.driver_data = 0;
    block_register(&ata_device);
    printf("[ATA]: Registered block device hda\n");
}