#include "vfs.h"
#include "kmalloc.h"
#include "util.h"
#include "stdio.h"

#define RAMDISK_SIZE (256 * 1024) // 256 KB

typedef struct ramdisk_file {
    char name[128]; //name of file 
    uint8_t *data; //address of where the data starts in memory
    uint32_t size; //size of file 
    uint32_t flags; //flags
    struct ramdisk_file *next; //next file in the ramdisk
} ramdisk_file_t;

static ramdisk_file_t *ramdisk_files = NULL; //declare firts ramdisk file as null
static fs_node_t *ram_root = NULL; //the root of the ramdisk that will be mounted to the /

static uint32_t ram_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    ramdisk_file_t *file = (ramdisk_file_t *)node->impl;
    if (offset >= file->size) return 0;
    if (offset + size > file->size) size = file->size - offset;
    memcpy(buffer, file->data + offset, size);
    return size;
}

static uint32_t ram_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    ramdisk_file_t *file = (ramdisk_file_t *)node->impl;
    
    // Auto-expand file if writing beyond current size
    if (offset + size > file->size) {
        uint32_t new_size = offset + size;
        uint8_t *new_data = (uint8_t *)kmalloc(new_size);
        if (file->data) {
            memcpy(new_data, file->data, file->size);
            kfree(file->data);
        }
        file->data = new_data;
        file->size = new_size;
        node->length = new_size;
    }
    
    memcpy(file->data + offset, buffer, size);
    return size;
}

static void ram_close(fs_node_t *node) {
    if (node != ram_root) {
        kfree(node);
    }
}

static fs_node_t *ram_finddir(fs_node_t *node, char *name) {
    (void)node;
    ramdisk_file_t *curr = ramdisk_files;
    while (curr) {
        if (strcmp(curr->name, name) == 0) {
            fs_node_t *res = (fs_node_t *)kmalloc(sizeof(fs_node_t));
            memset(res, 0, sizeof(fs_node_t));
            strcpy(res->name, curr->name);
            res->flags = curr->flags;
            res->length = curr->size;
            res->read = ram_read;
            res->write = ram_write;
            res->close = ram_close;
            res->impl = (uint32_t)curr;
            return res;
        }
        curr = curr->next;
    }
    return NULL;
}

static struct dirent *ram_readdir(fs_node_t *node, uint32_t index) {
    (void)node;
    ramdisk_file_t *curr = ramdisk_files;
    uint32_t i = 0;
    while (curr && i < index) {
        curr = curr->next;
        i++;
    }
    if (curr) {
        static struct dirent de;
        strcpy(de.name, curr->name);
        de.ino = index;
        return &de;
    }
    return NULL;
}

static int ram_mkdir(fs_node_t *node, const char *name, uint32_t mode) {
    (void)node; (void)mode;
    return ramdisk_create(name); // Basic flat ramdisk doesn't really support subdirs well, but let's allow "flat" creation
}

static int ram_touch(fs_node_t *node, const char *name, uint32_t mode) {
    (void)node; (void)mode;
    return ramdisk_create(name);
}

fs_node_t *init_ramdisk_vfs(void) {
    if (ram_root) return ram_root;
    
    ram_root = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(ram_root, 0, sizeof(fs_node_t));
    strcpy(ram_root->name, "tmp");
    ram_root->flags = VFS_DIRECTORY;
    ram_root->finddir = ram_finddir;
    ram_root->readdir = ram_readdir;
    ram_root->mkdir = ram_mkdir;
    ram_root->touch = ram_touch;
    ram_root->close = ram_close;
    return ram_root;
}

int ramdisk_create(const char *name) {
    // Check if exists
    ramdisk_file_t *curr = ramdisk_files;
    while (curr) {
        if (strcmp(curr->name, name) == 0) return -1;
        curr = curr->next;
    }
    
    ramdisk_file_t *new_file = (ramdisk_file_t *)kmalloc(sizeof(ramdisk_file_t));
    memset(new_file, 0, sizeof(ramdisk_file_t));
    strcpy(new_file->name, name);
    new_file->flags = VFS_FILE;
    new_file->next = ramdisk_files;
    ramdisk_files = new_file;
    return 0;
}
