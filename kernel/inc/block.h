#ifndef BLOCK_H
#define BLOCK_H

#include "stdint.h"


#define MAX_BLOCK_DEVICES 16
#define BLOCK_SECTOR_SIZE 512

typedef struct block_device
{
    char name[32];

    uint32_t sector_size;
    uint32_t total_sectors;

    bool (*read)(
        struct block_device *dev,
        uint32_t lba,
        uint32_t sector_count,
        void *buffer);

    bool (*write)(
        struct block_device *dev,
        uint32_t lba,
        uint32_t sector_count,
        const void *buffer);

    void *driver_data;

} block_device_t;

bool block_register(block_device_t *dev);

block_device_t *block_get(const char *name);

bool block_read(
    block_device_t *dev,
    uint32_t lba,
    uint32_t sector_count,
    uint8_t *buffer);

bool block_write(
    block_device_t *dev,
    uint32_t lba,
    uint32_t sector_count,
    uint8_t *buffer);

#endif