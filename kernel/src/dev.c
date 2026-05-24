#include "kmalloc.h"
#include "util.h"
#include "vga.h"
#include "stdio.h"
#include "vfs.h"

static fs_node_t *dev_root;
static fs_node_t *vga_node;

static uint32_t vga_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    (void)node; (void)offset;
    for (uint32_t i = 0; i < size; i++) {
        putc(buffer[i]);
    }
    return size;
}

static struct dirent *dev_readdir(fs_node_t *node, uint32_t index) {
    static struct dirent de;
    if (index == 0) {
        strcpy(de.name, "vga");
        de.ino = 0;
        return &de;
    }
    return NULL;
}

static fs_node_t *dev_finddir(fs_node_t *node, char *name) {
    if (strcmp(name, "vga") == 0) {
        return vga_node;
    }
    return NULL;
}

static void dev_close(fs_node_t *node) {
    // Mount points and static devices should not be kfree'd
    (void)node;
}

void init_dev_vfs(void) {
    dev_root = (fs_node_t*)kmalloc(sizeof(fs_node_t));
    memset(dev_root, 0, sizeof(fs_node_t));
    strcpy(dev_root->name, "dev");
    dev_root->flags = VFS_DIRECTORY;
    dev_root->readdir = dev_readdir;
    dev_root->finddir = dev_finddir;
    dev_root->close = dev_close;

    vga_node = (fs_node_t*)kmalloc(sizeof(fs_node_t));
    memset(vga_node, 0, sizeof(fs_node_t));
    strcpy(vga_node->name, "vga");
    vga_node->flags = VFS_CHARDEVICE;
    vga_node->write = vga_write;
    vga_node->close = dev_close;

    vfs_mount(dev_root);
}

// We need a function to create a proper root directory
// fs_node_t *init_root_vfs(void) {
//     fs_node_t *root = (fs_node_t*)kmalloc(sizeof(fs_node_t));
//     memset(root, 0, sizeof(fs_node_t));
//     strcpy(root->name, "/");
//     root->flags = VFS_DIRECTORY;
//     // We will need a way to "mount" things here.
//     return root;
// }