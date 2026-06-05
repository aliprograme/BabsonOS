#include "ata.h"
#include "util.h"
#include "block.h"
#include "stdio.h"
#include "idt.h"

#define ATA_PRIMARY_DATA        0x1F0
#define ATA_PRIMARY_ERR         0x1F1
#define ATA_PRIMARY_SECCNT      0x1F2
#define ATA_PRIMARY_LBA_LO      0x1F3
#define ATA_PRIMARY_LBA_MID     0x1F4
#define ATA_PRIMARY_LBA_HI      0x1F5
#define ATA_PRIMARY_DRIVE       0x1F6
#define ATA_PRIMARY_STATUS      0x1F7
#define ATA_PRIMARY_CMD         0x1F7

#define ATA_SECONDARY_DATA      0x170

#define ATA_STATUS_BSY          0x80
#define ATA_STATUS_DRDY         0x40
#define ATA_STATUS_DF           0x20
#define ATA_STATUS_DRQ          0x08
#define ATA_STATUS_ERR          0x01

#define ATA_CMD_READ_PIO        0x20
#define ATA_CMD_READ_PIO_EXT    0x24
#define ATA_CMD_WRITE_PIO       0x30
#define ATA_CMD_WRITE_PIO_EXT   0x34
#define ATA_CMD_IDENTIFY        0xEC
#define ATA_CMD_FLUSH_CACHE     0xE7

#define ATA_DRIVE_MASTER        0xA0
#define ATA_DRIVE_SLAVE         0xB0
#define ATA_LBA_MODE            0x40

#define ATA_TIMEOUT_MS          5000
#define ATA_MAX_RETRIES         3

typedef struct {
    block_device_t block_dev;
    uint16_t io_base;
    uint8_t  drive_select;
    bool     lba48_supported;
    uint64_t total_sectors;
    char     model[41];
    bool     present;
} ata_drive_t;

static ata_drive_t ata_drives[4]; /* Primary master/slave, secondary master/slave */
static uint32_t ata_drive_count = 0;

block_device_t *ata_get_device()
{
    return &ata_drives[0].block_dev;
}

static inline uint8_t ata_read_status(ata_drive_t *drive) {
    return inPortB(drive->io_base + 7);
}

static inline bool ata_status_bsy(uint8_t status) {
    return status & ATA_STATUS_BSY;
}

static inline bool ata_status_drq(uint8_t status) {
    return status & ATA_STATUS_DRQ;
}

static inline bool ata_status_err(uint8_t status) {
    return status & ATA_STATUS_ERR;
}

static void ata_delay_400ns(ata_drive_t *drive) {
    /* Read status port 4 times = ~400ns delay */
    inPortB(drive->io_base + 7);
    inPortB(drive->io_base + 7);
    inPortB(drive->io_base + 7);
    inPortB(drive->io_base + 7);
}

static int ata_wait_for_status(ata_drive_t *drive, uint8_t mask, uint8_t wanted, uint32_t timeout_ms) {
    uint32_t elapsed = 0;
    
    while (elapsed < timeout_ms) {
        uint8_t status = ata_read_status(drive);
        
        if (ata_status_err(status)) {
            uint8_t error = inPortB(drive->io_base + 1);
            printf("ATA: error 0x%02x\n", error);
            return -1;
        }
        
        if ((status & mask) == wanted) {
            return 0;
        }
        
        /* Simple delay - in real kernel use timer */
        for (volatile int i = 0; i < 1000; i++);
        elapsed++;
    }
    
    return -1; /* Timeout */
}

static int ata_select_drive(ata_drive_t *drive) {
    outPortB(drive->io_base + 6, drive->drive_select);
    ata_delay_400ns(drive);
    
    /* Wait for drive to be ready */
    return ata_wait_for_status(drive, ATA_STATUS_BSY, 0, 1000);
}

static int ata_identify(ata_drive_t *drive) {
    if (ata_select_drive(drive) < 0) {
        return -1;
    }
    
    /* Send IDENTIFY command */
    outPortB(drive->io_base + 2, 0);
    outPortB(drive->io_base + 3, 0);
    outPortB(drive->io_base + 4, 0);
    outPortB(drive->io_base + 5, 0);
    outPortB(drive->io_base + 7, ATA_CMD_IDENTIFY);
    
    ata_delay_400ns(drive);
    
    uint8_t status = ata_read_status(drive);
    if (status == 0) {
        return -1; /* No device */
    }
    
    if (ata_wait_for_status(drive, ATA_STATUS_BSY | ATA_STATUS_DRQ, 
                            ATA_STATUS_DRQ, 1000) < 0) {
        return -1;
    }
    
    /* Read identification data */
    uint16_t identify_data[256];
    for (int i = 0; i < 256; i++) {
        identify_data[i] = inPortW(drive->io_base);
    }
    
    /* Extract info */
    drive->present = true;
    
    /* Model name (words 27-46, byte-swapped) */
    for (int i = 0; i < 20; i++) {
        drive->model[i * 2] = identify_data[27 + i] >> 8;
        drive->model[i * 2 + 1] = identify_data[27 + i] & 0xFF;
    }
    drive->model[40] = '\0';
    
    /* Trim trailing spaces */
    for (int i = 39; i >= 0 && drive->model[i] == ' '; i--) {
        drive->model[i] = '\0';
    }
    
    /* Check LBA48 support (word 83, bit 10) */
    drive->lba48_supported = (identify_data[83] & (1 << 10)) != 0;
    
    /* Total sectors */
    if (drive->lba48_supported) {
        drive->total_sectors = ((uint64_t)identify_data[103] << 48) |
                               ((uint64_t)identify_data[102] << 32) |
                               ((uint64_t)identify_data[101] << 16) |
                               identify_data[100];
    } else {
        drive->total_sectors = ((uint32_t)identify_data[61] << 16) | 
                               identify_data[60];
    }
    
    // printf("ATA: %s | LBA48=%s | Sectors=%llu\n",
    //        drive->model,
    //        drive->lba48_supported ? "yes" : "no",
    //        drive->total_sectors);
    
    return 0;
}

static bool ata_pio_read(ata_drive_t *drive, uint64_t lba,  uint32_t sector_count, uint8_t *buffer) {
    if (!drive->present || !buffer || sector_count == 0) {
        return false;
    }
    
    if (ata_select_drive(drive) < 0) {
        return false;
    }
    
    uint16_t *buf16 = (uint16_t *)buffer;
    
    if (drive->lba48_supported && lba > 0x0FFFFFFF) {
        /* LBA48 */
        uint8_t lba_lo = lba & 0xFF;
        uint8_t lba_mid = (lba >> 8) & 0xFF;
        uint8_t lba_hi = (lba >> 16) & 0xFF;
        uint8_t lba_lo_ext = (lba >> 24) & 0xFF;
        uint8_t lba_mid_ext = (lba >> 32) & 0xFF;
        uint8_t lba_hi_ext = (lba >> 40) & 0xFF;
        
        outPortB(drive->io_base + 1, 0); /* Features */
        outPortB(drive->io_base + 2, sector_count >> 8);
        outPortB(drive->io_base + 3, lba_hi_ext);
        outPortB(drive->io_base + 4, lba_mid_ext);
        outPortB(drive->io_base + 5, lba_lo_ext);
        outPortB(drive->io_base + 2, sector_count & 0xFF);
        outPortB(drive->io_base + 3, lba_hi);
        outPortB(drive->io_base + 4, lba_mid);
        outPortB(drive->io_base + 5, lba_lo);
        outPortB(drive->io_base + 6, drive->drive_select | ATA_LBA_MODE);
        outPortB(drive->io_base + 7, ATA_CMD_READ_PIO_EXT);
    } else {
        /* LBA28 */
        outPortB(drive->io_base + 2, sector_count);
        outPortB(drive->io_base + 3, lba & 0xFF);
        outPortB(drive->io_base + 4, (lba >> 8) & 0xFF);
        outPortB(drive->io_base + 5, (lba >> 16) & 0xFF);
        outPortB(drive->io_base + 6, drive->drive_select | ATA_LBA_MODE | 
                  ((lba >> 24) & 0x0F));
        outPortB(drive->io_base + 7, ATA_CMD_READ_PIO);
    }
    
    for (uint32_t s = 0; s < sector_count; s++) {
        if (ata_wait_for_status(drive, ATA_STATUS_BSY | ATA_STATUS_DRQ,
                                ATA_STATUS_DRQ, ATA_TIMEOUT_MS) < 0) {
            printf("ATA: read timeout at sector %u\n", (uint32_t)lba + s);
            return false;
        }
        
        for (int i = 0; i < 256; i++) {
            *buf16++ = inPortW(drive->io_base);
        }
    }
    
    return true;
}

static bool ata_pio_write(ata_drive_t *drive, uint64_t lba, uint32_t sector_count, const uint8_t *buffer) {
    if (!drive->present || !buffer || sector_count == 0) {
        return false;
    }
    
    if (ata_select_drive(drive) < 0) {
        return false;
    }
    
    const uint16_t *buf16 = (const uint16_t *)buffer;
    
    if (drive->lba48_supported && lba > 0x0FFFFFFF) {
        /* LBA48 write */
        outPortB(drive->io_base + 2, sector_count >> 8);
        outPortB(drive->io_base + 3, (lba >> 24) & 0xFF);
        outPortB(drive->io_base + 4, (lba >> 32) & 0xFF);
        outPortB(drive->io_base + 5, (lba >> 40) & 0xFF);
        outPortB(drive->io_base + 2, sector_count & 0xFF);
        outPortB(drive->io_base + 3, lba & 0xFF);
        outPortB(drive->io_base + 4, (lba >> 8) & 0xFF);
        outPortB(drive->io_base + 5, (lba >> 16) & 0xFF);
        outPortB(drive->io_base + 6, drive->drive_select | ATA_LBA_MODE);
        outPortB(drive->io_base + 7, ATA_CMD_WRITE_PIO_EXT);
    } else {
        /* LBA28 write */
        outPortB(drive->io_base + 2, sector_count);
        outPortB(drive->io_base + 3, lba & 0xFF);
        outPortB(drive->io_base + 4, (lba >> 8) & 0xFF);
        outPortB(drive->io_base + 5, (lba >> 16) & 0xFF);
        outPortB(drive->io_base + 6, drive->drive_select | ATA_LBA_MODE |
                  ((lba >> 24) & 0x0F));
        outPortB(drive->io_base + 7, ATA_CMD_WRITE_PIO);
    }
    
    for (uint32_t s = 0; s < sector_count; s++) {
        if (ata_wait_for_status(drive, ATA_STATUS_BSY | ATA_STATUS_DRQ,
                                ATA_STATUS_DRQ, ATA_TIMEOUT_MS) < 0) {
            return false;
        }
        
        for (int i = 0; i < 256; i++) {
            outPortW(drive->io_base, *buf16++);
        }
        
        /* Flush after each sector */
        outPortB(drive->io_base + 7, ATA_CMD_FLUSH_CACHE);
        ata_wait_for_status(drive, ATA_STATUS_BSY, 0, ATA_TIMEOUT_MS);
    }
    
    return true;
}

/* Block device wrappers */
static bool ata_block_read(block_device_t *dev, uint32_t lba,  uint32_t sector_count, void *buffer) {
    ata_drive_t *drive = (ata_drive_t *)dev->driver_data;
    if (!drive) return false;
    
    /* Break large reads into manageable chunks */
    uint8_t *buf8 = (uint8_t *)buffer;
    uint32_t remaining = sector_count;
    uint32_t current_lba = lba;
    
    while (remaining > 0) {
        uint32_t chunk = (remaining > 255) ? 255 : remaining;
        
        for (int retry = 0; retry < ATA_MAX_RETRIES; retry++) {
            if (ata_pio_read(drive, current_lba, chunk, buf8)) {
                break;
            }
            if (retry == ATA_MAX_RETRIES - 1) {
                printf("ATA: read failed after %d retries (LBA %u)\n",
                       ATA_MAX_RETRIES, current_lba);
                return false;
            }
        }
        
        buf8 += chunk * 512;
        current_lba += chunk;
        remaining -= chunk;
    }
    
    return true;
}

static bool ata_block_write(block_device_t *dev, uint32_t lba, uint32_t sector_count, const void *buffer) {
    ata_drive_t *drive = (ata_drive_t *)dev->driver_data;
    if (!drive) return false;
    
    uint8_t *buf8 = (uint8_t *)buffer;
    uint32_t remaining = sector_count;
    uint32_t current_lba = lba;
    
    while (remaining > 0) {
        uint32_t chunk = (remaining > 255) ? 255 : remaining;
        
        for (int retry = 0; retry < ATA_MAX_RETRIES; retry++) {
            if (ata_pio_write(drive, current_lba, chunk, buf8)) {
                break;
            }
            if (retry == ATA_MAX_RETRIES - 1) {
                printf("ATA: write failed after %d retries (LBA %u)\n",
                       ATA_MAX_RETRIES, current_lba);
                return false;
            }
        }
        
        buf8 += chunk * 512;
        current_lba += chunk;
        remaining -= chunk;
    }
    
    return true;
}

/* Legacy compatibility */
int ata_read_sectors(uint32_t lba, uint8_t sector_count, uint8_t *target_buffer) {
    if (ata_drive_count == 0) return -1;
    
    ata_drive_t *drive = &ata_drives[0]; /* Primary master */
    if (!drive->present) return -1;
    
    return ata_block_read(&drive->block_dev, lba, sector_count, target_buffer) ? 0 : -1;
}

static void dummy_ata_irq_handler(struct InterruptRegisters *regs) {
    (void)regs;
    /* ATA IRQ received. We are using PIO polling, so we just acknowledge it implicitly via EOI in irq_handler */
}

void ata_init() {
    static bool initialized = false;
    if (initialized) return;
    initialized = true;

    // printf("[ATA]: Initializing ATA controller...\n");
    
    irq_install_handler(14, dummy_ata_irq_handler);
    
    /* Initialize primary master */
    ata_drives[0].io_base = ATA_PRIMARY_DATA;
    ata_drives[0].drive_select = ATA_DRIVE_MASTER;
    
    if (ata_identify(&ata_drives[0]) == 0) {
        ata_drives[0].block_dev.sector_size = 512;
        ata_drives[0].block_dev.total_sectors = (uint32_t)ata_drives[0].total_sectors;
        ata_drives[0].block_dev.read = ata_block_read;
        ata_drives[0].block_dev.write = ata_block_write;
        ata_drives[0].block_dev.driver_data = &ata_drives[0];
        strcpy(ata_drives[0].block_dev.name, "hda");
        
        block_register(&ata_drives[0].block_dev);
        // printf("[ATA]: Registered hda (%llu sectors)\n", ata_drives[0].total_sectors);
        ata_drive_count++;
    } else {
        printf("[ATA]: Primary master not detected\n");
    }
    
    /* TODO: Add secondary master/slave detection if needed */
}