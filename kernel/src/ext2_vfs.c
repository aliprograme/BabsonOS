#include "ext2.h"
#include "vfs.h"
#include "kmalloc.h"
#include "util.h"
#include "stdio.h"

#define MAX_MOUNTED_FILESYSTEMS 8

// Global state tracking active partitions
static ext2_fs_t *active_ext2_mounts[MAX_MOUNTED_FILESYSTEMS] = {0};

typedef struct ext2_vfs_node
{
    fs_node_t vfs_node;
    ext2_fs_t *fs;
    ext2_inode_t inode;
    uint32_t ino;
} ext2_vfs_node_t;

static fs_node_t *ext2_vfs_finddir(fs_node_t *node, char *name);
static struct dirent *ext2_vfs_readdir(fs_node_t *node, uint32_t index);
static uint32_t ext2_vfs_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);
static uint32_t ext2_vfs_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);
static void ext2_vfs_close(fs_node_t *node);

// 🔥 ADD THESE FORWARD DECLARATIONS HERE TO FIX THE COMPILER ERRORS
static int ext2_vfs_mkdir(fs_node_t *node, const char *name, uint32_t mode);
static int ext2_vfs_touch(fs_node_t *node, const char *name, uint32_t mode);

static fs_node_t *ext2_create_vfs_node(ext2_fs_t *fs, uint32_t ino, const char *name, uint32_t flags)
{
    ext2_vfs_node_t *vnode = kmalloc(sizeof(ext2_vfs_node_t));
    if (!vnode)
        return NULL;

    memset(vnode, 0, sizeof(ext2_vfs_node_t));

    if (name)
    {
        strncpy(vnode->vfs_node.name, name, sizeof(vnode->vfs_node.name) - 1);
    }

    vnode->vfs_node.flags = flags;
    vnode->vfs_node.ptr = (void *)vnode;
    vnode->vfs_node.readdir = ext2_vfs_readdir;
    vnode->vfs_node.finddir = ext2_vfs_finddir;
    vnode->vfs_node.read = ext2_vfs_read;
    vnode->vfs_node.write = ext2_vfs_write;
    vnode->vfs_node.close = ext2_vfs_close;

    // 🔥 NEW COMPILATION ASSIGNMENTS
    vnode->vfs_node.mkdir = ext2_vfs_mkdir;
    vnode->vfs_node.touch = ext2_vfs_touch;

    vnode->fs = fs;
    vnode->ino = ino;

    if (ext2_read_inode(fs, ino, &vnode->inode) < 0)
    {
        kfree(vnode);
        return NULL;
    }

    vnode->vfs_node.length = vnode->inode.size;

    uint16_t mode = vnode->inode.mode & EXT2_S_IFMT;
    switch (mode)
    {
    case EXT2_S_IFDIR:
        vnode->vfs_node.flags |= VFS_DIRECTORY;
        break;
    case EXT2_S_IFREG:
        vnode->vfs_node.flags |= VFS_FILE;
        break;
    case EXT2_S_IFLNK:
        vnode->vfs_node.flags |= VFS_SYMLINK;
        break;
    case EXT2_S_IFCHR:
        vnode->vfs_node.flags |= VFS_CHARDEVICE;
        break;
    case EXT2_S_IFBLK:
        vnode->vfs_node.flags |= VFS_BLOCKDEVICE;
        break;
    }

    return &vnode->vfs_node;
}

static int ext2_vfs_create_node(fs_node_t *parent_node, const char *name, uint32_t mode, uint8_t ft_type) {
    if (!parent_node || !parent_node->ptr || !name) return -1;

    ext2_vfs_node_t *parent_vnode = (ext2_vfs_node_t *)parent_node->ptr;
    ext2_fs_t *fs = parent_vnode->fs;

    // 1. Allocate an available disk inode ID
    uint32_t new_ino = 0;
    if (ext2_alloc_inode(fs, parent_vnode->ino, mode, &new_ino) < 0) return -1;

    // 2. Initialize the fresh child Inode properties structure
    ext2_inode_t new_inode;
    memset(&new_inode, 0, sizeof(ext2_inode_t));
    new_inode.mode = mode;
    new_inode.links_count = 1;
    new_inode.size = 0;

    // If it's a directory, configure '.' and '..' structure records instantly
    if ((mode & EXT2_S_IFMT) == EXT2_S_IFDIR) {
        uint32_t new_block = 0;
        if (ext2_alloc_block(fs, &new_block) >= 0) {
            new_inode.block[0] = new_block;
            new_inode.size = fs->block_size;
            new_inode.links_count = 2; // Including backlink configuration loops

            uint8_t *dir_block = kmalloc(fs->block_size);
            memset(dir_block, 0, fs->block_size);

            // Construct dot record row
            ext2_dir_entry_t *dot = (ext2_dir_entry_t *)dir_block;
            dot->inode = new_ino;
            dot->rec_len = 12;
            dot->name_len = 1;
            dot->file_type = EXT2_FT_DIR;
            dot->name[0] = '.';

            // Construct double-dot parent link row
            ext2_dir_entry_t *dotdot = (ext2_dir_entry_t *)(dir_block + 12);
            dotdot->inode = parent_vnode->ino;
            dotdot->rec_len = fs->block_size - 12;
            dotdot->name_len = 2;
            dotdot->file_type = EXT2_FT_DIR;
            dotdot->name[0] = '.';
            dotdot->name[1] = '.';

            ext2_write_block(fs, new_block, dir_block);
            kfree(dir_block);
        }
    }

    // 3. Write the new child inode structure onto its disk table index
    uint32_t table_block = ext2_ino_to_block(fs, new_ino);
    uint32_t table_offset = ext2_ino_to_offset(fs, new_ino);
    uint8_t *block_buf = kmalloc(fs->block_size);
    ext2_read_block(fs, table_block, block_buf);
    memcpy(block_buf + table_offset, &new_inode, sizeof(ext2_inode_t));
    ext2_write_block(fs, table_block, block_buf);
    kfree(block_buf);

    // 4. Register the new descriptor row entry mapping inside the parent directory
    if (ext2_add_dirent(fs, &parent_vnode->inode, parent_vnode->ino, new_ino, name, ft_type) < 0) {
        return -1;
    }

    return 0;
}

static void ext2_vfs_close(fs_node_t *node)
{
    if (!node || !node->ptr)
        return;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (vnode->ino != EXT2_ROOT_INO)
    {
        kfree(vnode);
    }
}

static fs_node_t *ext2_vfs_finddir(fs_node_t *node, char *name)
{
    if (!node || !node->ptr || !name)
        return NULL;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (!(vnode->vfs_node.flags & VFS_DIRECTORY))
    {
        return NULL;
    }

    uint32_t ino;
    if (ext2_find_dirent(vnode->fs, &vnode->inode, name, &ino) < 0)
    {
        return NULL;
    }

    ext2_inode_t child_inode;
    if (ext2_read_inode(vnode->fs, ino, &child_inode) < 0)
    {
        return NULL;
    }

    uint32_t child_flags = VFS_FILE;
    uint16_t mode = child_inode.mode & EXT2_S_IFMT;
    switch (mode)
    {
    case EXT2_S_IFDIR:
        child_flags = VFS_DIRECTORY;
        break;
    case EXT2_S_IFREG:
        child_flags = VFS_FILE;
        break;
    case EXT2_S_IFLNK:
        child_flags = VFS_SYMLINK;
        break;
    case EXT2_S_IFCHR:
        child_flags = VFS_CHARDEVICE;
        break;
    case EXT2_S_IFBLK:
        child_flags = VFS_BLOCKDEVICE;
        break;
    }

    return ext2_create_vfs_node(vnode->fs, ino, name, child_flags);
}

static struct dirent *ext2_vfs_readdir(fs_node_t *node, uint32_t index)
{
    if (!node || !node->ptr)
        return NULL;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (!(vnode->vfs_node.flags & VFS_DIRECTORY))
    {
        return NULL;
    }

    static struct dirent de;
    uint32_t current_idx = 0;
    uint32_t offset = 0;

    while (offset < vnode->inode.size)
    {
        uint32_t ino, rec_len;
        char name[256];

        int ret = ext2_read_dirent(vnode->fs, &vnode->inode, offset,
                                   &ino, name, sizeof(name), &rec_len);
        if (ret <= 0)
            break;

        if (ino != 0)
        {
            if (current_idx == index)
            {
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

static int ext2_vfs_mkdir(fs_node_t *node, const char *name, uint32_t mode) {
    (void)mode; // Suppress unused parameter warning cleanly
    uint32_t ext_mode = EXT2_S_IFDIR | 0755; 
    return ext2_vfs_create_node(node, name, ext_mode, EXT2_FT_DIR);
}

static int ext2_vfs_touch(fs_node_t *node, const char *name, uint32_t mode) {
    (void)mode; // Suppress unused parameter warning cleanly
    uint32_t ext_mode = EXT2_S_IFREG | 0644;
    return ext2_vfs_create_node(node, name, ext_mode, EXT2_FT_REG_FILE);
}

static uint32_t ext2_vfs_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    if (!node || !node->ptr || !buffer)
        return 0;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (vnode->vfs_node.flags & VFS_DIRECTORY)
    {
        return 0;
    }

    return ext2_read_inode_data(vnode->fs, &vnode->inode, offset, size, buffer);
}

static uint32_t ext2_vfs_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    if (!node || !node->ptr || !buffer)
        return 0;

    ext2_vfs_node_t *vnode = (ext2_vfs_node_t *)node->ptr;

    if (vnode->vfs_node.flags & VFS_DIRECTORY)
    {
        return 0;
    }

    // 🔥 Added vnode->ino here so size/block changes get committed
    int ret = ext2_write_inode_data(vnode->fs, &vnode->inode, vnode->ino, offset, size, buffer);
    
    // Sync VFS length representation
    if (ret > 0) {
        vnode->vfs_node.length = vnode->inode.size;
    }
    
    return (ret < 0) ? 0 : (uint32_t)ret;
}
// Generates a pure standalone node tracking Inode #2.
fs_node_t *ext2_mount(block_device_t *dev)
{
    if (!dev)
    {
        printf("EXT2: Invalid block device instance.\n");
        return NULL;
    }

    ext2_fs_t *fs = NULL;

    for (int i = 0; i < MAX_MOUNTED_FILESYSTEMS; i++)
    {
        if (active_ext2_mounts[i] != NULL && active_ext2_mounts[i]->dev == dev)
        {
            fs = active_ext2_mounts[i];
            break;
        }
    }

    if (!fs)
    {
        fs = ext2_init(dev);
        if (!fs)
        {
            return NULL;
        }

        int registered = 0;
        for (int i = 0; i < MAX_MOUNTED_FILESYSTEMS; i++)
        {
            if (active_ext2_mounts[i] == NULL)
            {
                active_ext2_mounts[i] = fs;
                registered = 1;
                break;
            }
        }

        if (!registered)
        {
            ext2_unmount(fs);
            return NULL;
        }
    }

    // Create a standalone root node configuration representing Inode #2 (Root)
    // We name it "ext_root" and tag it as VFS_DIRECTORY instead of forcing VFS_MOUNTPOINT.
    fs_node_t *root = ext2_create_vfs_node(fs, EXT2_ROOT_INO, "ext_root", VFS_DIRECTORY);
    return root;
}