#include "dev.h"
#include "vfs.h"
#include "stdio.h"
#include "kmalloc.h"
#include "util.h"
#include "keyboard_buffer.h"
#include "vga.h"
#include "console.h"
#include "framebuffer.h"

#define MAX_DEV_NODES 32

// Dynamic DevFS Registry Tracking States
static fs_node_t *dev_root;
static fs_node_t *dev_nodes[MAX_DEV_NODES];
static int dev_node_count = 0;

/* ---------------- VFS CHARACTER DEVICE HOOKS ---------------- */

static uint32_t vga_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    (void)node; (void)offset;
    for (uint32_t i = 0; i < size; i++) {
        // putc(buffer[i]);
        char str[2] = {buffer[i], '\0'};
        fb_puts(str, 0xFFFFFF);
    }
    return size;
}

static uint32_t keyboard_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    (void)node; (void)offset;
    return keyboard_buffer_read((char *)buffer, size);
}

static void dev_close(fs_node_t *node) {
    (void)node;
}

/* ---------------- BLOCK VFS READ/WRITE SECTOR ADAPTERS ---------------- */

static uint32_t hda_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    block_device_t *dev = (block_device_t *)node->ptr;
    if (!dev || !dev->read) return 0;

    uint32_t sector_size = dev->sector_size;
    uint32_t start_sector = offset / sector_size;
    uint32_t end_sector   = (offset + size) / sector_size;
    uint32_t sector_count = end_sector - start_sector + 1;

    uint8_t *temp = kmalloc(sector_count * sector_size);
    if (!temp) return 0;

    if (!dev->read(dev, start_sector, sector_count, temp)) {
        kfree(temp);
        return 0;
    }

    memcpy(buffer, temp + (offset % sector_size), size);
    kfree(temp);
    return size;
}

static uint32_t hda_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    block_device_t *dev = (block_device_t *)node->ptr;
    if (!dev || !dev->write) return 0;

    uint32_t sector_size = dev->sector_size;
    uint32_t start_sector = offset / sector_size;
    uint32_t end_sector   = (offset + size) / sector_size;
    uint32_t sector_count = end_sector - start_sector + 1;

    uint8_t *temp = kmalloc(sector_count * sector_size);
    if (!temp) return 0;

    // Read modified sector bounds into buffer safely to protect untouched neighboring data
    if (!dev->read(dev, start_sector, sector_count, temp)) {
        kfree(temp);
        return 0;
    }

    memcpy(temp + (offset % sector_size), buffer, size);
    bool success = dev->write(dev, start_sector, sector_count, temp);
    kfree(temp);

    return success ? size : 0;
}

/* ---------------- DEVFS VFS ROUTING CORE ---------------- */

static struct dirent *dev_readdir(fs_node_t *node, uint32_t index) {
    (void)node;
    if (index < (uint32_t)dev_node_count) {
        static struct dirent de;
        strcpy(de.name, dev_nodes[index]->name);
        de.ino = index;
        return &de;
    }
    return NULL;
}

static fs_node_t *dev_finddir(fs_node_t *node, char *name) {
    (void)node;
    for (int i = 0; i < dev_node_count; i++) {
        if (strcmp(name, dev_nodes[i]->name) == 0) {
            return dev_nodes[i];
        }
    }
    return NULL;
}

/* ---------------- REGISTRATION EXPORTS ---------------- */

void vfs_register_block_device(const char *name, block_device_t *dev) {
    if (dev_node_count >= MAX_DEV_NODES) {
        printf("VFS: Cannot register device /dev/%s. Max /dev slots reached.\n", name);
        return;
    }

    fs_node_t *node = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    if (!node) return;
    memset(node, 0, sizeof(fs_node_t));

    strcpy(node->name, name);
    node->flags = VFS_BLOCKDEVICE; 
    node->read  = hda_read;
    node->write = hda_write;
    node->close = dev_close;
    node->ptr   = (void *)dev; 

    dev_nodes[dev_node_count++] = node;
    // printf("[DEVFS]: Registered block device /dev/%s\n", name);
}

void init_dev_vfs(void) {
    dev_root = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(dev_root, 0, sizeof(fs_node_t));
    strcpy(dev_root->name, "dev");
    dev_root->flags = VFS_DIRECTORY;
    dev_root->readdir = dev_readdir;
    dev_root->finddir = dev_finddir;
    dev_root->close = dev_close;

    // Build Static Character Devices
    fs_node_t *vga_node = kmalloc(sizeof(fs_node_t));
    memset(vga_node, 0, sizeof(fs_node_t));
    strcpy(vga_node->name, "vga");
    vga_node->flags = VFS_CHARDEVICE;
    vga_node->write = vga_write;
    dev_nodes[dev_node_count++] = vga_node;

    fs_node_t *keyboard_node = kmalloc(sizeof(fs_node_t));
    memset(keyboard_node, 0, sizeof(fs_node_t));
    strcpy(keyboard_node->name, "keyboard");
    keyboard_node->flags = VFS_CHARDEVICE;
    keyboard_node->read = keyboard_read;
    dev_nodes[dev_node_count++] = keyboard_node;

    fs_node_t *console_node = kmalloc(sizeof(fs_node_t));
    memset(console_node, 0, sizeof(fs_node_t));
    strcpy(console_node->name, "console");
    console_node->flags = VFS_CHARDEVICE;
    console_node->read = keyboard_read;
    console_node->write = vga_write;
    dev_nodes[dev_node_count++] = console_node;

    vfs_mkdir("/dev");
    vfs_mount_to("/dev", dev_root);
}