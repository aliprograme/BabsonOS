#include "ext2.h"
#include "kmalloc.h"
#include "stdio.h"
#include "util.h"

static inline uint32_t ext2_block_to_lba(ext2_fs_t *fs, uint32_t block)
{
    uint32_t sectors_per_block = fs->block_size / fs->dev->sector_size;
    return block * sectors_per_block;
}

/* ---------------- BLOCK READ ---------------- */
void ext2_read_block(ext2_fs_t *fs, uint32_t block, void *buffer)
{
    uint32_t lba = ext2_block_to_lba(fs, block);

    fs->dev->read(
        fs->dev,
        lba,
        fs->block_size / fs->dev->sector_size,
        buffer
    );
}

/* ---------------- SUPERBLOCK ---------------- */
static int ext2_read_superblock(ext2_fs_t *fs)
{
    uint8_t buf[1024];

    /*
        EXT2 superblock is always at byte offset 1024.
        That means:
            sector 2 + sector 3
        on a 512-byte ATA disk.
    */

    if (!fs->dev->read(fs->dev, 2, 2, buf))
    {
        printf("EXT2: failed to read superblock\n");
        return -1;
    }

    memcpy(&fs->sb, buf, sizeof(ext2_superblock_t));

    printf("EXT2 MAGIC = %x\n", fs->sb.magic);

    if (fs->sb.magic != EXT2_MAGIC)
    {
        printf("EXT2: invalid magic\n");
        return -1;
    }

    fs->block_size = 1024 << fs->sb.log_block_size;

    printf("EXT2: block size = %d\n", fs->block_size);

    return 0;
}

/* ---------------- INIT ----------------- */
ext2_fs_t *ext2_init(block_device_t *dev)
{
    ext2_fs_t *fs = kmalloc(sizeof(ext2_fs_t));
    memset(fs, 0, sizeof(ext2_fs_t));

    fs->dev = dev;

    if (ext2_read_superblock(fs) < 0)
        return NULL;

    printf("EXT2: mounted OK | block size = %d\n", fs->block_size);

    return fs;
}