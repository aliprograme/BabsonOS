#ifndef EXT2_H
#define EXT2_H

#include "stdint.h"
#include "stdbool.h"
#include "block.h"

#define EXT2_MAGIC 0xEF53

typedef struct {
    uint32_t inodes_count;
    uint32_t blocks_count;
    uint32_t reserved_blocks;
    uint32_t free_blocks;
    uint32_t free_inodes;
    uint32_t first_data_block;
    uint32_t log_block_size;
    uint32_t log_frag_size;
    uint32_t blocks_per_group;
    uint32_t frags_per_group;
    uint32_t inodes_per_group;
    uint32_t mount_time;
    uint32_t write_time;
    uint16_t mount_count;
    uint16_t max_mount_count;
    uint16_t magic;
} ext2_superblock_t;

typedef struct {
    block_device_t *dev;

    ext2_superblock_t sb;

    uint32_t block_size;
} ext2_fs_t;

ext2_fs_t *ext2_init(block_device_t *dev);

void ext2_read_block(ext2_fs_t *fs, uint32_t block, void *buffer);

#endif