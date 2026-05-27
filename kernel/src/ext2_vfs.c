#include "ext2.h"
#include "vfs.h"
#include "kmalloc.h"
#include "util.h"
#include "stdio.h"

typedef struct ext2_vfs_node {
    fs_node_t vfs_node;
    ext2_fs_t *fs;
    ext2_inode_t inode;
    uint32_t ino;
} ext2_vfs_node_t;

static ext2_fs_t *g_fs = NULL;

static fs_node_t *ext2_vfs_finddir(fs_node_t *node, char *name);
static struct dirent *ext2_vfs_readdir(fs_node_t *node, uint32_t index);
static uint32_t ext2_vfs_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);
static uint32_t ext2_vfs_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);
static void ext2_vfs_close(fs_node_t *node);

static fs_node_t *ext2_create_vfs_node(ext2_fs_t *fs, uint32_t ino,
                                        const char *name, uint32_t flags) {
    ext2_vfs_node_t *vnode = kmalloc(sizeof(ext2_vfs_node_t));
    if (!vnode) return NULL;

    memset(vnode, 0, sizeof(ext2_vfs_node_t));

    if (name) {
        strncpy(vnode->vfs_node.name, name, sizeof(vnode->vfs_node.name) - 1);
    }

    vnode->vfs_node.flags = flags;
    vnode->vfs_node.ptr = (void *)vnode;
    vnode->vfs_node.readdir = ext2_vfs_readdir;
    vnode->vfs_node.finddir = ext2_vfs_finddir;
    vnode->vfs_node.read = ext2_vfs_read;
    vnode->vfs_node.write = ext2_vfs_write;
    vnode->vfs_node.close = ext2_vfs_close;

    vnode->fs = fs;
    vnode->ino = ino;

    if (ext2_read_inode(fs, ino, &vnode->inode) < 0) {
        kfree(vnode);
        return NULL;
    }

    vnode->vfs_node.length = vnode->inode.size;

    uint16_t mode = vnode->inode.mode & EXT2_S_IFMT;
    switch (mode) {
        case EXT2_S_IFDIR:     vnode->vfs_node.flags |= VFS_DIRECTORY; break;
        case EXT2_S_IFREG:     vnode->vfs_node.flags |= VFS_FILE; break;
        case EXT2_S_IFLNK:     vnode->vfs_node.flags |= VFS_SYMLINK; break;
        case EXT2_S_IFCHR:     vnode->vfs_node.flags |= VFS_CHARDEVICE; break;
        case EXT2_S_IFBLK:     vnode->vfs_node.flags |= VFS_BLOCKDEVICE; break;
    }

    return &vnode->vfs_node;
}

static void ext2_vfs_close(fs_node_t *node) {
    if (!node || !node->ptr) return;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (vnode->ino != EXT2_ROOT_INO) {
        kfree(vnode);
    }
}

static fs_node_t *ext2_vfs_finddir(fs_node_t *node, char *name) {
    if (!node || !node->ptr || !name) return NULL;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (!(vnode->vfs_node.flags & VFS_DIRECTORY)) {
        return NULL;
    }

    uint32_t ino;
    if (ext2_find_dirent(vnode->fs, &vnode->inode, name, &ino) < 0) {
        return NULL;
    }

    ext2_inode_t child_inode;
    if (ext2_read_inode(vnode->fs, ino, &child_inode) < 0) {
        return NULL;
    }

    uint32_t child_flags = VFS_FILE;
    uint16_t mode = child_inode.mode & EXT2_S_IFMT;
    switch (mode) {
        case EXT2_S_IFDIR:     child_flags = VFS_DIRECTORY; break;
        case EXT2_S_IFREG:     child_flags = VFS_FILE; break;
        case EXT2_S_IFLNK:     child_flags = VFS_SYMLINK; break;
        case EXT2_S_IFCHR:     child_flags = VFS_CHARDEVICE; break;
        case EXT2_S_IFBLK:     child_flags = VFS_BLOCKDEVICE; break;
    }

    return ext2_create_vfs_node(vnode->fs, ino, name, child_flags);
}

static struct dirent *ext2_vfs_readdir(fs_node_t *node, uint32_t index) {
    if (!node || !node->ptr) return NULL;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (!(vnode->vfs_node.flags & VFS_DIRECTORY)) {
        return NULL;
    }

    static struct dirent de;
    uint32_t current_idx = 0;
    uint32_t offset = 0;

    while (offset < vnode->inode.size) {
        uint32_t ino, rec_len;
        char name[256];

        int ret = ext2_read_dirent(vnode->fs, &vnode->inode, offset,
                                   &ino, name, sizeof(name), &rec_len);
        if (ret <= 0) break;

        if (ino != 0) {
            if (current_idx == index) {
                strncpy(de.name, name, sizeof(de.name) - 1);
                de.name[sizeof(de.name) - 1] = '\0';
                de.ino = ino;
                return &de;
            }
            current_idx++;
        }

        offset += rec_len;
    }

    return NULL;
}

static uint32_t ext2_vfs_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    if (!node || !node->ptr || !buffer) return 0;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (vnode->vfs_node.flags & VFS_DIRECTORY) {
        return 0;
    }

    return ext2_read_inode_data(vnode->fs, &vnode->inode, offset, size, buffer);
}

static uint32_t ext2_vfs_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    if (!node || !node->ptr || !buffer) return 0;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (vnode->vfs_node.flags & VFS_DIRECTORY) {
        return 0;
    }

    int ret = ext2_write_inode_data(vnode->fs, &vnode->inode, offset, size, buffer);
    return (ret < 0) ? 0 : (uint32_t)ret;
}

fs_node_t *ext2_mount(block_device_t *dev) {
    if (!dev) {
        printf("EXT2: no block device\n");
        return NULL;
    }

    g_fs = ext2_init(dev);
    if (!g_fs) {
        printf("EXT2: initialization failed\n");
        return NULL;
    }

    fs_node_t *root = ext2_create_vfs_node(g_fs, EXT2_ROOT_INO, "ext2",
                                            VFS_DIRECTORY | VFS_MOUNTPOINT);
    if (!root) {
        ext2_unmount(g_fs);
        g_fs = NULL;
        return NULL;
    }

    printf("EXT2: mounted at /\n");
    return root;
}