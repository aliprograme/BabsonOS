#include "kmalloc.h"
#include "util.h"
#include "vga.h"
#include "stdio.h"
#include "vfs.h"
#include "keyboard_buffer.h"
#include "block.h"
#include "ata.h"

static fs_node_t *dev_root;
static fs_node_t *vga_node;
static fs_node_t *keyboard_node;
static fs_node_t *console_node;
static fs_node_t *hda_node;

/* ---------------- VGA ---------------- */

static uint32_t vga_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    (void)node;
    (void)offset;

    for (uint32_t i = 0; i < size; i++)
        putc(buffer[i]);

    return size;
}

/* ---------------- KEYBOARD ---------------- */

static uint32_t keyboard_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    (void)node;
    (void)offset;

    return keyboard_buffer_read((char *)buffer, size);
}

/* ---------------- CONSOLE ---------------- */

static uint32_t console_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    return vga_write(node, offset, size, buffer);
}

static uint32_t console_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    return keyboard_read(node, offset, size, buffer);
}

/* ---------------- HDA READ ---------------- */

static uint32_t hda_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    printf("[DEBUG] : hda_read offset=%d size=%d\n", offset, size);
    block_device_t *dev = (block_device_t *)node->ptr;

    if (!dev || !dev->read)
        return 0;

    uint32_t sector_size = dev->sector_size;

    uint32_t start_sector = offset / sector_size;
    uint32_t end_sector   = (offset + size) / sector_size;
    uint32_t sector_count = end_sector - start_sector + 1;

    uint8_t temp[sector_count * sector_size];

    if (!dev->read(dev, start_sector, sector_count, temp))
        return 0;

    memcpy(buffer,
           temp + (offset % sector_size),
           size);

    return size;
}

/* ---------------- HDA WRITE ---------------- */

static uint32_t hda_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    block_device_t *dev = (block_device_t *)node->ptr;

    if (!dev || !dev->write)
        return 0;

    uint32_t sector_size = dev->sector_size;

    uint32_t start_sector = offset / sector_size;
    uint32_t end_sector   = (offset + size) / sector_size;
    uint32_t sector_count = end_sector - start_sector + 1;

    uint8_t temp[sector_count * sector_size];

    if (!dev->read(dev, start_sector, sector_count, temp))
        return 0;

    memcpy(temp + (offset % sector_size),
           buffer,
           size);

    return dev->write(dev, start_sector, sector_count, temp)
        ? size
        : 0;
}

/* ---------------- DIRECTORY LISTING ---------------- */

static struct dirent *dev_readdir(fs_node_t *node, uint32_t index)
{
    static struct dirent de;

    if (index == 0) { strcpy(de.name, "vga");      return &de; }
    if (index == 1) { strcpy(de.name, "keyboard"); return &de; }
    if (index == 2) { strcpy(de.name, "console");  return &de; }
    if (index == 3) { strcpy(de.name, "hda");      return &de; }

    return NULL;
}

/* ---------------- FIND ---------------- */

static fs_node_t *dev_finddir(fs_node_t *node, char *name)
{
    if (strcmp(name, "vga") == 0)      return vga_node;
    if (strcmp(name, "keyboard") == 0) return keyboard_node;
    if (strcmp(name, "console") == 0)  return console_node;
    if (strcmp(name, "hda") == 0)      return hda_node;

    return NULL;
}

/* ---------------- INIT ---------------- */

static void dev_close(fs_node_t *node)
{
    (void)node;
}

void init_dev_vfs(void)
{
    dev_root = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(dev_root, 0, sizeof(fs_node_t));
    strcpy(dev_root->name, "dev");
    dev_root->flags = VFS_DIRECTORY;
    dev_root->readdir = dev_readdir;
    dev_root->finddir = dev_finddir;
    dev_root->close = dev_close;

    /* VGA */
    vga_node = kmalloc(sizeof(fs_node_t));
    memset(vga_node, 0, sizeof(fs_node_t));
    strcpy(vga_node->name, "vga");
    vga_node->flags = VFS_CHARDEVICE;
    vga_node->write = vga_write;
    vga_node->close = dev_close;

    /* KEYBOARD */
    keyboard_node = kmalloc(sizeof(fs_node_t));
    memset(keyboard_node, 0, sizeof(fs_node_t));
    strcpy(keyboard_node->name, "keyboard");
    keyboard_node->flags = VFS_CHARDEVICE;
    keyboard_node->read = keyboard_read;
    keyboard_node->close = dev_close;

    /* CONSOLE */
    console_node = kmalloc(sizeof(fs_node_t));
    memset(console_node, 0, sizeof(fs_node_t));
    strcpy(console_node->name, "console");
    console_node->flags = VFS_CHARDEVICE;
    console_node->read = console_read;
    console_node->write = console_write;
    console_node->close = dev_close;

    /* HDA (BLOCK DEVICE WRAPPED IN VFS) */
    hda_node = kmalloc(sizeof(fs_node_t));
    memset(hda_node, 0, sizeof(fs_node_t));
    strcpy(hda_node->name, "hda");
    hda_node->flags = VFS_BLOCKDEVICE;
    hda_node->read = hda_read;
    hda_node->write = hda_write;
    hda_node->close = dev_close;

    /* IMPORTANT: THIS IS CORRECT */
    hda_node->ptr = ata_get_device();

    vfs_mount(dev_root);
}