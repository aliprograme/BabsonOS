#ifndef EXT2_H
#define EXT2_H

#include "stdint.h"
struct block_device;
struct fs_node;

typedef struct block_device block_device_t;
typedef struct fs_node fs_node_t;

#define EXT2_MAGIC              0xEF53
#define EXT2_ROOT_INO           2

/* Inode types */
#define EXT2_S_IFMT             0xF000
#define EXT2_S_IFDIR            0x4000
#define EXT2_S_IFREG            0x8000
#define EXT2_S_IFLNK            0xA000
#define EXT2_S_IFCHR            0x2000
#define EXT2_S_IFBLK            0x6000

#define EXT2_GOOD_OLD_INODE_SIZE 128

/* Directory entry file types */
#define EXT2_FT_UNKNOWN         0
#define EXT2_FT_REG_FILE        1
#define EXT2_FT_DIR             2
#define EXT2_FT_CHRDEV          3
#define EXT2_FT_BLKDEV          4
#define EXT2_FT_FIFO            5
#define EXT2_FT_SOCK            6
#define EXT2_FT_SYMLINK         7

/* Block group descriptor */
typedef struct __attribute__((packed)) {
    uint32_t block_bitmap;
    uint32_t inode_bitmap;
    uint32_t inode_table;
    uint16_t free_blocks_count;
    uint16_t free_inodes_count;
    uint16_t used_dirs_count;
    uint16_t pad;
    uint32_t reserved[3];
} ext2_group_desc_t;

/* Superblock */
typedef struct __attribute__((packed)) {
    uint32_t inodes_count;
    uint32_t blocks_count;
    uint32_t r_blocks_count;
    uint32_t free_blocks_count;
    uint32_t free_inodes_count;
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
    uint16_t state;
    uint16_t errors;
    uint16_t minor_rev_level;
    uint32_t lastcheck;
    uint32_t checkinterval;
    uint32_t creator_os;
    uint32_t rev_level;
    uint16_t def_resuid;
    uint16_t def_resgid;
    uint32_t first_ino;
    uint16_t inode_size;
    uint16_t block_group_nr;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint8_t  uuid[16];
    char     volume_name[16];
    char     last_mounted[64];
    uint32_t algo_bitmap;
} ext2_superblock_t;

/* Inode */
typedef struct __attribute__((packed)) {
    uint16_t mode;
    uint16_t uid;
    uint32_t size;
    uint32_t atime;
    uint32_t ctime;
    uint32_t mtime;
    uint32_t dtime;
    uint16_t gid;
    uint16_t links_count;
    uint32_t blocks;
    uint32_t flags;
    uint32_t osd1;
    uint32_t block[15];
    uint32_t generation;
    uint32_t file_acl;
    uint32_t dir_acl;
    uint32_t faddr;
    uint8_t  osd2[12];
} ext2_inode_t;

/* Directory entry (on-disk format) */
typedef struct __attribute__((packed)) {
    uint32_t inode;
    uint16_t rec_len;
    uint8_t  name_len;
    uint8_t  file_type;
    char     name[];
} ext2_dir_entry_t;

/* Filesystem instance */
typedef struct ext2_fs {
    block_device_t *dev;
    ext2_superblock_t sb;
    uint32_t block_size;
    uint32_t sectors_per_block;
    uint32_t inodes_per_group;
    uint32_t blocks_per_group;
    uint32_t group_count;
    uint32_t inode_size;
    uint32_t first_ino;
    ext2_group_desc_t *group_desc_table;
    struct ext2_cache_entry *block_cache;
    uint32_t cache_size;
    uint32_t cache_hits;
    uint32_t cache_misses;
    bool mounted;
    uint32_t mount_flags;
} ext2_fs_t;

/* VFS integration */
fs_node_t *ext2_mount(block_device_t *dev);
int ext2_unmount(ext2_fs_t *fs);

/* Low-level operations */
ext2_fs_t *ext2_init(block_device_t *dev);
void ext2_read_block(ext2_fs_t *fs, uint32_t block, void *buffer);
int ext2_write_block(ext2_fs_t *fs, uint32_t block, const void *buffer);

/* Inode operations */
int ext2_read_inode(ext2_fs_t *fs, uint32_t ino, ext2_inode_t *inode);
int ext2_read_inode_data(ext2_fs_t *fs, ext2_inode_t *inode,uint32_t offset, uint32_t size, uint8_t *buffer);
int ext2_write_inode_data(ext2_fs_t *fs, ext2_inode_t *inode, uint32_t ino, uint32_t offset, uint32_t size, const uint8_t *buffer);
int ext2_alloc_inode(ext2_fs_t *fs, uint32_t parent_ino, uint32_t mode, uint32_t *out_ino);
int ext2_alloc_block(ext2_fs_t *fs, uint32_t *out_block);

/* Directory operations — NEW SIGNATURES */
int ext2_read_dirent(ext2_fs_t *fs, ext2_inode_t *dir_inode, uint32_t offset,uint32_t *out_ino, char *out_name, uint32_t name_buf_size,uint32_t *out_rec_len);
int ext2_find_dirent(ext2_fs_t *fs, ext2_inode_t *dir_inode,const char *name, uint32_t *out_ino);
int ext2_add_dirent(ext2_fs_t *fs, ext2_inode_t *parent_inode, uint32_t parent_ino, uint32_t child_ino, const char *name, uint8_t type);

/* Path resolution */
uint32_t ext2_resolve_path(ext2_fs_t *fs, const char *path);

/* Utility */
static inline uint32_t ext2_block_to_lba(ext2_fs_t *fs, uint32_t block) {
    return block * fs->sectors_per_block;
}

static inline uint32_t ext2_ino_to_group(ext2_fs_t *fs, uint32_t ino) {
    return (ino - 1) / fs->inodes_per_group;
}

static inline uint32_t ext2_ino_to_index(ext2_fs_t *fs, uint32_t ino) {
    return (ino - 1) % fs->inodes_per_group;
}

static inline uint32_t ext2_ino_to_block(ext2_fs_t *fs, uint32_t ino) {
    uint32_t group = ext2_ino_to_group(fs, ino);
    uint32_t index = ext2_ino_to_index(fs, ino);
    return fs->group_desc_table[group].inode_table +
           (index * fs->inode_size) / fs->block_size;
}

static inline uint32_t ext2_ino_to_offset(ext2_fs_t *fs, uint32_t ino) {
    return (ext2_ino_to_index(fs, ino) * fs->inode_size) % fs->block_size;
}


#endif