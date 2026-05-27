#ifndef ATA_H
#define ATA_H

#include "stdint.h"

/* Legacy port definitions */
#define ATA_DATA        0x1F0
#define ATA_FEATURES    0x1F1
#define ATA_SECTOR_CNT  0x1F2
#define ATA_LBA_LOW     0x1F3
#define ATA_LBA_MID     0x1F4
#define ATA_LBA_HIGH    0x1F5
#define ATA_DRIVE_SEL   0x1F6
#define ATA_COMMAND     0x1F7
#define ATA_STATUS      0x1F7

#define ATA_CMD_READ    0x20
#define ATA_STATUS_BSY  0x80
#define ATA_STATUS_DRQ  0x08

/* forward declaration */
struct block_device;

typedef struct block_device block_device_t;

/* Legacy API (kept for compatibility) */
int ata_read_sectors(uint32_t lba, uint8_t sector_count, uint8_t *target_buffer);
void ata_init();
block_device_t *ata_get_device();

/* New block-device based API is preferred - see block.h */

#endif