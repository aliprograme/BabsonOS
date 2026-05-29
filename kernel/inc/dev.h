#ifndef DEVFS_H
#define DEVFS_H

#include "block.h"

/**
 * Initializes the devfs backend tree and maps static /dev entries
 */
void init_dev_vfs(void);

/**
 * Public export to dynamically bind block devices into the /dev layout array
 */
void vfs_register_block_device(const char *name, block_device_t *dev);

#endif // DEVFS_H