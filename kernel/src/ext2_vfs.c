#include "ext2.h"
#include "vfs.h"
#include "kmalloc.h"
#include "util.h"
#include "stdio.h"

static ext2_fs_t *fs;
static fs_node_t ext2_root;

/* ---------- ROOT FINDDIR ---------- */
static fs_node_t *ext2_finddir(fs_node_t *node, char *name)
{
    (void)node;

    printf("EXT2: lookup %s\n", name);

    // TODO: inode lookup later
    return NULL;
}

/* ---------- ROOT READDIR ---------- */
static struct dirent *ext2_readdir(fs_node_t *node, uint32_t index)
{
    (void)node;

    static struct dirent de;

    // TEMP: fake test entries
    if (index == 0)
    {
        strcpy(de.name, "init");
        de.ino = 1;
        return &de;
    }

    if (index == 1)
    {
        strcpy(de.name, "bin");
        de.ino = 2;
        return &de;
    }

    return NULL;
}

/* ---------- READ FILE (TEMP BLOCK TEST) ---------- */
static uint32_t ext2_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    (void)node;

    // TEMP: raw block read test
    ext2_read_block(fs, 2, buffer); // block 2 as test

    return size;
}

/* ---------- INIT EXT2 FS ---------- */
fs_node_t *ext2_mount(block_device_t *dev)
{
    fs = ext2_init(dev);
    if (!fs)
    {
        printf("EXT2: init failed\n");
        return NULL;
    }

    memset(&ext2_root, 0, sizeof(fs_node_t));

    strcpy(ext2_root.name, "ext2");

    ext2_root.flags = VFS_DIRECTORY | VFS_MOUNTPOINT;
    ext2_root.ptr = &ext2_root; // self-root (important trick)

    ext2_root.readdir = ext2_readdir;
    ext2_root.finddir = ext2_finddir;
    ext2_root.read = ext2_read;

    printf("EXT2: mounted successfully\n");

    return &ext2_root;
}