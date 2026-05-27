#include "block.h"
#include "util.h"

static block_device_t *devices[MAX_BLOCK_DEVICES];

static uint32_t device_count = 0;

bool block_register(block_device_t *dev)
{
    if (device_count >= MAX_BLOCK_DEVICES)
        return false;

    devices[device_count++] = dev;

    return true;
}

block_device_t *block_get(const char *name)
{
    for (uint32_t i = 0; i < device_count; i++)
    {
        if (strcmp(devices[i]->name, name) == 0)
            return devices[i];
    }

    return NULL;
}

bool block_read(block_device_t *dev,uint32_t lba,uint32_t sector_count,uint8_t *buffer)
{
    if (!dev || !dev->read)
        return false;

    return dev->read(dev, lba,sector_count, buffer);
}

bool block_write(block_device_t *dev,uint32_t lba,uint32_t sector_count,uint8_t *buffer)
{
    if (!dev || !dev->write)
        return false;

    return dev->write(dev, lba,sector_count, buffer);
}

uint32_t block_device_count(void) {
    return device_count;
}