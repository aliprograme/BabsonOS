#include "ext2.h"
#include "kmalloc.h"
#include "util.h"
#include "stdio.h"
#include "block.h"
#include "vfs.h"

#define EXT2_CACHE_SIZE         16
#define EXT2_MAX_SYMLINK_DEPTH  8

typedef struct ext2_cache_entry {
    uint32_t block_num;
    uint8_t *data;
    bool dirty;
    bool valid;
    uint32_t last_access;
} ext2_cache_entry_t;

static uint32_t cache_clock = 0;

/* ---------------- BLOCK I/O ---------------- */

void ext2_read_block(ext2_fs_t *fs, uint32_t block, void *buffer) {
    if (!fs || !buffer || block >= fs->sb.blocks_count) {
        return;
    }

    for (uint32_t i = 0; i < fs->cache_size; i++) {
        if (fs->block_cache[i].valid && fs->block_cache[i].block_num == block) {
            memcpy(buffer, fs->block_cache[i].data, fs->block_size);
            fs->block_cache[i].last_access = ++cache_clock;
            fs->cache_hits++;
            return;
        }
    }

    fs->cache_misses++;

    uint32_t lba = ext2_block_to_lba(fs, block);
    uint32_t sectors = fs->sectors_per_block;

    if (!fs->dev->read(fs->dev, lba, sectors, buffer)) {
        printf("EXT2: block read failed (block %u, lba %u)\n", block, lba);
        return;
    }

    uint32_t lru_idx = 0;
    uint32_t lru_time = 0xFFFFFFFF;

    for (uint32_t i = 0; i < fs->cache_size; i++) {
        if (!fs->block_cache[i].valid) {
            lru_idx = i;
            break;
        }
        if (fs->block_cache[i].last_access < lru_time) {
            lru_time = fs->block_cache[i].last_access;
            lru_idx = i;
        }
    }

    if (fs->block_cache[lru_idx].valid && fs->block_cache[lru_idx].dirty) {
        uint32_t old_lba = ext2_block_to_lba(fs, fs->block_cache[lru_idx].block_num);
        fs->dev->write(fs->dev, old_lba, sectors, fs->block_cache[lru_idx].data);
    }

    fs->block_cache[lru_idx].block_num = block;
    memcpy(fs->block_cache[lru_idx].data, buffer, fs->block_size);
    fs->block_cache[lru_idx].dirty = false;
    fs->block_cache[lru_idx].valid = true;
    fs->block_cache[lru_idx].last_access = ++cache_clock;
}

int ext2_write_block(ext2_fs_t *fs, uint32_t block, const void *buffer) {
    if (!fs || !buffer || block >= fs->sb.blocks_count) {
        return -1;
    }

    // 1. Update the cache if the block is already present
    for (uint32_t i = 0; i < fs->cache_size; i++) {
        if (fs->block_cache[i].valid && fs->block_cache[i].block_num == block) {
            memcpy(fs->block_cache[i].data, buffer, fs->block_size);
            fs->block_cache[i].dirty = false; // Mark as clean since we'll write it now
            fs->block_cache[i].last_access = ++cache_clock;
            break;
        }
    }

    // 2. Immediate write to physical media (Write-through)
    uint32_t lba = ext2_block_to_lba(fs, block);
    uint32_t sectors = fs->sectors_per_block;

    if (!fs->dev->write(fs->dev, lba, sectors, buffer)) {
        printf("EXT2: block write failed (block %u)\n", block);
        return -1;
    }

    return 0;
}

static int ext2_flush_cache(ext2_fs_t *fs) {
    int flushed = 0;
    for (uint32_t i = 0; i < fs->cache_size; i++) {
        if (fs->block_cache[i].valid && fs->block_cache[i].dirty) {
            uint32_t lba = ext2_block_to_lba(fs, fs->block_cache[i].block_num);
            fs->dev->write(fs->dev, lba, fs->sectors_per_block,
                          fs->block_cache[i].data);
            fs->block_cache[i].dirty = false;
            flushed++;
        }
    }
    return flushed;
}

/* ---------------- SUPERBLOCK ---------------- */

static int ext2_read_superblock(ext2_fs_t *fs) {
    uint8_t buf[1024];

    if (!fs->dev->read(fs->dev, 2, 2, buf)) {
        printf("EXT2: failed to read superblock\n");
        return -1;
    }

    memcpy(&fs->sb, buf, sizeof(ext2_superblock_t));

    if (fs->sb.magic != EXT2_MAGIC) {
        printf("EXT2: invalid magic (got 0x%04x, expected 0x%04x)\n",
               fs->sb.magic, EXT2_MAGIC);
        return -1;
    }

    if (fs->sb.state == 2) {
        printf("EXT2: WARNING: filesystem has errors, run fsck\n");
    }

    fs->block_size = 1024 << fs->sb.log_block_size;
    fs->sectors_per_block = fs->block_size / fs->dev->sector_size;

    if (fs->sb.rev_level >= 1) {
        fs->inode_size = fs->sb.inode_size;
        fs->first_ino = fs->sb.first_ino;
    } else {
        fs->inode_size = EXT2_GOOD_OLD_INODE_SIZE;
        fs->first_ino = 11;
    }

    fs->inodes_per_group = fs->sb.inodes_per_group;
    fs->blocks_per_group = fs->sb.blocks_per_group;
    fs->group_count = (fs->sb.blocks_count + fs->blocks_per_group - 1) / fs->blocks_per_group;

    printf("EXT2: rev=%u, block_size=%u, inodes=%u, blocks=%u, groups=%u\n",
           fs->sb.rev_level, fs->block_size, fs->sb.inodes_count,
           fs->sb.blocks_count, fs->group_count);

    return 0;
}

/* ---------------- GROUP DESCRIPTORS ---------------- */

static int ext2_read_group_desc_table(ext2_fs_t *fs) {
    uint32_t gd_block = (fs->block_size == 1024) ? 2 : 1;
    uint32_t gd_size = fs->group_count * sizeof(ext2_group_desc_t);
    uint32_t gd_sectors = (gd_size + fs->dev->sector_size - 1) / fs->dev->sector_size;

    fs->group_desc_table = kmalloc(gd_size);
    if (!fs->group_desc_table) {
        printf("EXT2: failed to allocate group descriptor table\n");
        return -1;
    }

    uint8_t *temp_buf = kmalloc(gd_sectors * fs->dev->sector_size);
    if (!temp_buf) {
        kfree(fs->group_desc_table);
        fs->group_desc_table = NULL;
        return -1;
    }

    if (!fs->dev->read(fs->dev, ext2_block_to_lba(fs, gd_block), gd_sectors, temp_buf)) {
        printf("EXT2: failed to read group descriptor table\n");
        kfree(temp_buf);
        kfree(fs->group_desc_table);
        fs->group_desc_table = NULL;
        return -1;
    }

    memcpy(fs->group_desc_table, temp_buf, gd_size);
    kfree(temp_buf);

    return 0;
}

/* ---------------- INODE OPERATIONS ---------------- */
int ext2_alloc_inode(ext2_fs_t *fs, uint32_t parent_ino, uint32_t mode, uint32_t *out_ino) {
    if (!fs || !out_ino) return -1;

    // Pick a target block group (use the parent directory's group to maintain reference locality)
    uint32_t group = ext2_ino_to_group(fs, parent_ino);
    uint8_t *bitmap_buf = kmalloc(fs->block_size);
    if (!bitmap_buf) return -1;

    // Search groups starting from the locality suggestion loop
    for (uint32_t g = 0; g < fs->group_count; g++) {
        uint32_t target_group = (group + g) % fs->group_count;
        if (fs->group_desc_table[target_group].free_inodes_count == 0) continue;

        uint32_t bitmap_block = fs->group_desc_table[target_group].inode_bitmap;
        ext2_read_block(fs, bitmap_block, bitmap_buf);

        for (uint32_t i = 0; i < fs->inodes_per_group; i++) {
            uint32_t byte_idx = i / 8;
            uint32_t bit_idx = i % 8;

            if (!(bitmap_buf[byte_idx] & (1 << bit_idx))) {
                // Found a free bit slot! Mark it allocated
                bitmap_buf[byte_idx] |= (1 << bit_idx);
                ext2_write_block(fs, bitmap_block, bitmap_buf);

                // Calculate the true global absolute inode index
                uint32_t allocated_ino = target_group * fs->inodes_per_group + i + 1;

                // Update metadata tracking structures
                fs->group_desc_table[target_group].free_inodes_count--;
                if ((mode & EXT2_S_IFMT) == EXT2_S_IFDIR) {
                    fs->group_desc_table[target_group].used_dirs_count++;
                }

                // Write modified group descriptor configurations back to disk
                uint32_t gd_block = (fs->block_size == 1024) ? 2 : 1;
                uint8_t *gd_buf = kmalloc(fs->block_size);
                if (gd_buf) {
                    memset(gd_buf, 0, fs->block_size);
                    memcpy(gd_buf, fs->group_desc_table, fs->group_count * sizeof(ext2_group_desc_t));
                    ext2_write_block(fs, gd_block, gd_buf);
                    kfree(gd_buf);
                }

                kfree(bitmap_buf);
                *out_ino = allocated_ino;
                return 0;
            }
        }
    }

    kfree(bitmap_buf);
    printf("EXT2: Out of available free inodes\n");
    return -1;
}

int ext2_alloc_block(ext2_fs_t *fs, uint32_t *out_block) {
    uint8_t *bitmap_buf = kmalloc(fs->block_size);
    if (!bitmap_buf) return -1;

    for (uint32_t g = 0; g < fs->group_count; g++) {
        if (fs->group_desc_table[g].free_blocks_count == 0) continue;

        uint32_t bitmap_block = fs->group_desc_table[g].block_bitmap;
        ext2_read_block(fs, bitmap_block, bitmap_buf);

        for (uint32_t i = 0; i < fs->blocks_per_group; i++) {
            uint32_t byte_idx = i / 8;
            uint32_t bit_idx = i % 8;

            if (!(bitmap_buf[byte_idx] & (1 << bit_idx))) {
                bitmap_buf[byte_idx] |= (1 << bit_idx);
                ext2_write_block(fs, bitmap_block, bitmap_buf);

                uint32_t allocated_block = g * fs->blocks_per_group + i + fs->sb.first_data_block;

                fs->group_desc_table[g].free_blocks_count--;
                uint32_t gd_block = (fs->block_size == 1024) ? 2 : 1;
                uint8_t *gd_buf = kmalloc(fs->block_size);
                if (gd_buf) {
                    memset(gd_buf, 0, fs->block_size);
                    memcpy(gd_buf, fs->group_desc_table, fs->group_count * sizeof(ext2_group_desc_t));
                    ext2_write_block(fs, gd_block, gd_buf);
                    kfree(gd_buf);
                }

                kfree(bitmap_buf);
                *out_block = allocated_block;
                return 0;
            }
        }
    }

    kfree(bitmap_buf);
    return -1;
}

int ext2_read_inode(ext2_fs_t *fs, uint32_t ino, ext2_inode_t *inode) {
    if (!fs || !inode || ino == 0 || ino > fs->sb.inodes_count) {
        return -1;
    }

    uint32_t block = ext2_ino_to_block(fs, ino);
    uint32_t offset = ext2_ino_to_offset(fs, ino);

    uint8_t *block_buf = kmalloc(fs->block_size);
    if (!block_buf) {
        return -1;
    }

    ext2_read_block(fs, block, block_buf);
    memcpy(inode, block_buf + offset, sizeof(ext2_inode_t));

    kfree(block_buf);
    return 0;
}

static uint32_t ext2_resolve_block(ext2_fs_t *fs, ext2_inode_t *inode, uint32_t block_idx) {
    if (block_idx < 12) {
        return inode->block[block_idx];
    }

    uint32_t entries_per_block = fs->block_size / sizeof(uint32_t);

    if (block_idx < 12 + entries_per_block) {
        uint32_t indirect_block = inode->block[12];
        if (!indirect_block) return 0;

        uint8_t *buf = kmalloc(fs->block_size);
        if (!buf) return 0;

        ext2_read_block(fs, indirect_block, buf);
        uint32_t result = ((uint32_t *)buf)[block_idx - 12];
        kfree(buf);
        return result;
    }

    if (block_idx < 12 + entries_per_block + entries_per_block * entries_per_block) {
        uint32_t dindirect_block = inode->block[13];
        if (!dindirect_block) return 0;

        uint8_t *buf1 = kmalloc(fs->block_size);
        uint8_t *buf2 = kmalloc(fs->block_size);
        if (!buf1 || !buf2) {
            kfree(buf1); kfree(buf2);
            return 0;
        }

        uint32_t idx = block_idx - 12 - entries_per_block;
        uint32_t a = idx / entries_per_block;
        uint32_t b = idx % entries_per_block;

        ext2_read_block(fs, dindirect_block, buf1);
        uint32_t indirect = ((uint32_t *)buf1)[a];
        if (!indirect) {
            kfree(buf1); kfree(buf2);
            return 0;
        }

        ext2_read_block(fs, indirect, buf2);
        uint32_t result = ((uint32_t *)buf2)[b];
        kfree(buf1); kfree(buf2);
        return result;
    }

    return 0;
}

int ext2_read_inode_data(ext2_fs_t *fs, ext2_inode_t *inode,uint32_t offset, uint32_t size, uint8_t *buffer) {
    if (!fs || !inode || !buffer || offset >= inode->size) {
        return 0;
    }

    if (offset + size > inode->size) {
        size = inode->size - offset;
    }

    uint32_t total_read = 0;
    uint32_t block_size = fs->block_size;

    while (size > 0) {
        uint32_t block_idx = offset / block_size;
        uint32_t block_offset = offset % block_size;
        uint32_t to_read = block_size - block_offset;

        if (to_read > size) {
            to_read = size;
        }

        uint32_t phys_block = ext2_resolve_block(fs, inode, block_idx);
        if (!phys_block) {
            memset(buffer + total_read, 0, to_read);
        } else {
            uint8_t *block_buf = kmalloc(block_size);
            if (!block_buf) break;

            ext2_read_block(fs, phys_block, block_buf);
            memcpy(buffer + total_read, block_buf + block_offset, to_read);
            kfree(block_buf);
        }

        total_read += to_read;
        offset += to_read;
        size -= to_read;
    }

    return total_read;
}

int ext2_write_inode_data(ext2_fs_t *fs, ext2_inode_t *inode, uint32_t ino, uint32_t offset, uint32_t size, const uint8_t *buffer) {
    if (!fs || !inode || !buffer || ino == 0) {
        return -1;
    }

    uint32_t total_written = 0;
    uint32_t block_size = fs->block_size;

    while (size > 0) {
        uint32_t block_idx = offset / block_size;
        uint32_t block_offset = offset % block_size;
        uint32_t to_write = block_size - block_offset;

        if (to_write > size) {
            to_write = size;
        }

        // 1. Resolve block, or allocate one if it doesn't exist yet
        uint32_t phys_block = ext2_resolve_block(fs, inode, block_idx);
        
        if (!phys_block) {
            uint32_t entries_per_block = fs->block_size / sizeof(uint32_t);

            if (block_idx < 12) {
                if (ext2_alloc_block(fs, &phys_block) < 0) {
                    printf("EXT2: Failed to allocate direct data block during write.\n");
                    break;
                }
                inode->block[block_idx] = phys_block;
                inode->blocks += fs->block_size / 512; 
            } else if (block_idx < 12 + entries_per_block) {
                // Single indirect block allocation
                uint32_t indirect_block = inode->block[12];
                if (!indirect_block) {
                    if (ext2_alloc_block(fs, &indirect_block) < 0) {
                        printf("EXT2: Failed to allocate indirect block.\n");
                        break;
                    }
                    inode->block[12] = indirect_block;
                    inode->blocks += fs->block_size / 512;
                    
                    uint8_t *zbuf = kmalloc(fs->block_size);
                    memset(zbuf, 0, fs->block_size);
                    ext2_write_block(fs, indirect_block, zbuf);
                    kfree(zbuf);
                }

                if (ext2_alloc_block(fs, &phys_block) < 0) {
                    printf("EXT2: Failed to allocate data block in indirect table.\n");
                    break;
                }

                uint32_t *indirect_buf = kmalloc(fs->block_size);
                ext2_read_block(fs, indirect_block, indirect_buf);
                indirect_buf[block_idx - 12] = phys_block;
                ext2_write_block(fs, indirect_block, indirect_buf);
                kfree(indirect_buf);
                
                inode->blocks += fs->block_size / 512;
            } else {
                printf("EXT2: Double/Triple indirect blocks not yet supported.\n");
                break;
            }

            // Initialize the freshly allocated block with zeroes
            uint8_t *zero_buf = kmalloc(fs->block_size);
            if (zero_buf) {
                memset(zero_buf, 0, fs->block_size);
                ext2_write_block(fs, phys_block, zero_buf);
                kfree(zero_buf);
            }
        }

        // 2. Perform the actual data block modification
        uint8_t *block_buf = kmalloc(block_size);
        if (!block_buf) break;

        ext2_read_block(fs, phys_block, block_buf);
        memcpy(block_buf + block_offset, buffer + total_written, to_write);
        ext2_write_block(fs, phys_block, block_buf);
        kfree(block_buf);

        total_written += to_write;
        offset += to_write;
        size -= to_write;
    }

    // 3. Update the file size metadata if we appended data
    if (offset > inode->size) {
        inode->size = offset;
    }

    // 4. Critical: Sync the modified inode metadata changes back to the physical disk table!
    uint32_t table_block = ext2_ino_to_block(fs, ino);
    uint32_t table_offset = ext2_ino_to_offset(fs, ino);
    uint8_t *ino_buf = kmalloc(block_size);
    if (ino_buf) {
        ext2_read_block(fs, table_block, ino_buf);
        memcpy(ino_buf + table_offset, inode, sizeof(ext2_inode_t));
        ext2_write_block(fs, table_block, ino_buf);
        kfree(ino_buf);
    }

    return total_written;
}

/* ---------------- DIRECTORY OPERATIONS — NEW API ---------------- */

int ext2_add_dirent(ext2_fs_t *fs, ext2_inode_t *parent_inode, uint32_t parent_ino, uint32_t child_ino, const char *name, uint8_t type) {
    uint32_t block_size = fs->block_size;
    uint8_t *block_buf = kmalloc(block_size);
    if (!block_buf) return -1;

    uint32_t name_len = strlen(name);
    uint32_t needed_len = 8 + ((name_len + 3) & ~3);

    // Iterate through current directory data blocks
    for (uint32_t block_idx = 0; block_idx < 12; block_idx++) {
        uint32_t phys_block = parent_inode->block[block_idx];
        
        // If the block isn't allocated yet, establish a fresh block linkage mapping
        if (!phys_block) {
            if (ext2_alloc_block(fs, &phys_block) < 0) {
                kfree(block_buf);
                return -1;
            }
            parent_inode->block[block_idx] = phys_block;
            parent_inode->size += block_size;
            memset(block_buf, 0, block_size);
            
            // Set up a clean empty directory container layout segment
            ext2_dir_entry_t *new_entry = (ext2_dir_entry_t *)block_buf;
            new_entry->inode = child_ino;
            new_entry->rec_len = block_size;
            new_entry->name_len = name_len;
            new_entry->file_type = type;
            memcpy(new_entry->name, name, name_len);

            ext2_write_block(fs, phys_block, block_buf);
            
            // Commit parent size changes back to disk table
            uint32_t p_table_block = ext2_ino_to_block(fs, parent_ino);
            uint32_t p_table_offset = ext2_ino_to_offset(fs, parent_ino);
            uint8_t *p_buf = kmalloc(block_size);
            if (p_buf) {
                ext2_read_block(fs, p_table_block, p_buf);
                memcpy(p_buf + p_table_offset, parent_inode, sizeof(ext2_inode_t));
                ext2_write_block(fs, p_table_block, p_buf);
                kfree(p_buf);
            }

            kfree(block_buf);
            return 0;
        }

        ext2_read_block(fs, phys_block, block_buf);
        uint32_t offset = 0;

        while (offset < block_size) {
            ext2_dir_entry_t *entry = (ext2_dir_entry_t *)(block_buf + offset);
            if (entry->rec_len == 0) break; // Safety against corrupted directory structure

            uint32_t real_entry_space = 8 + ((entry->name_len + 3) & ~3);

            // Check if this row can be split to host our new entry assignment
            if (entry->rec_len - real_entry_space >= needed_len) {
                uint32_t old_rec_len = entry->rec_len;
                entry->rec_len = real_entry_space;

                offset += real_entry_space;
                ext2_dir_entry_t *new_entry = (ext2_dir_entry_t *)(block_buf + offset);
                new_entry->inode = child_ino;
                new_entry->rec_len = old_rec_len - real_entry_space;
                new_entry->name_len = name_len;
                new_entry->file_type = type;
                memcpy(new_entry->name, name, name_len);

                ext2_write_block(fs, phys_block, block_buf);
                kfree(block_buf);
                return 0;
            }
            offset += entry->rec_len;
        }
    }

    kfree(block_buf);
    return -1;
}

int ext2_read_dirent(ext2_fs_t *fs, ext2_inode_t *dir_inode, uint32_t offset, uint32_t *out_ino, char *out_name, uint32_t name_buf_size,uint32_t *out_rec_len) {
    if (!fs || !dir_inode || !out_ino || !out_name || !out_rec_len)
        return -1;

    if (!(dir_inode->mode & EXT2_S_IFDIR))
        return -1;

    if (offset >= dir_inode->size)
        return 0;

    uint8_t *buf = kmalloc(fs->block_size);
    if (!buf) return -1;

    uint32_t block_idx = offset / fs->block_size;
    uint32_t block_offset = offset % fs->block_size;

    uint32_t phys_block = ext2_resolve_block(fs, dir_inode, block_idx);
    if (!phys_block) {
        kfree(buf);
        return -1;
    }

    ext2_read_block(fs, phys_block, buf);

    ext2_dir_entry_t *entry = (ext2_dir_entry_t *)(buf + block_offset);

    if (entry->inode == 0) {
        kfree(buf);
        return 0;
    }

    *out_ino = entry->inode;
    *out_rec_len = entry->rec_len;

    uint32_t copy_len = entry->name_len;
    if (copy_len >= name_buf_size)
        copy_len = name_buf_size - 1;

    memcpy(out_name, entry->name, copy_len);
    out_name[copy_len] = '\0';

    kfree(buf);
    return entry->rec_len;
}

int ext2_find_dirent(ext2_fs_t *fs, ext2_inode_t *dir_inode,const char *name, uint32_t *out_ino) {
    if (!fs || !dir_inode || !name || !out_ino)
        return -1;

    uint32_t offset = 0;

    while (offset < dir_inode->size) {
        uint32_t ino, rec_len;
        char entry_name[256];

        int ret = ext2_read_dirent(fs, dir_inode, offset,
                                   &ino, entry_name, sizeof(entry_name), &rec_len);
        if (ret <= 0) break;

        if (ino != 0 && strcmp(entry_name, name) == 0) {
            *out_ino = ino;
            return 0;
        }

        offset += rec_len;
    }

    return -1;
}

/* ---------------- PATH RESOLUTION ---------------- */

uint32_t ext2_resolve_path(ext2_fs_t *fs, const char *path) {
    if (!fs || !path || path[0] != '/') {
        return 0;
    }

    uint32_t current_ino = EXT2_ROOT_INO;

    if (path[1] == '\0') {
        return current_ino;
    }

    char path_copy[256];
    strncpy(path_copy, path + 1, sizeof(path_copy) - 1);
    path_copy[sizeof(path_copy) - 1] = '\0';

    char *token = strtok(path_copy, "/");
    ext2_inode_t inode;

    while (token) {
        if (ext2_read_inode(fs, current_ino, &inode) < 0) {
            return 0;
        }

        if (!(inode.mode & EXT2_S_IFDIR)) {
            return 0;
        }

        uint32_t ino;
        if (ext2_find_dirent(fs, &inode, token, &ino) < 0) {
            return 0;
        }

        current_ino = ino;
        token = strtok(NULL, "/");
    }

    return current_ino;
}

/* ---------------- INIT / CLEANUP ---------------- */

ext2_fs_t *ext2_init(block_device_t *dev) {
    if (!dev) {
        printf("EXT2: no device provided\n");
        return NULL;
    }

    ext2_fs_t *fs = kmalloc(sizeof(ext2_fs_t));
    if (!fs) {
        printf("EXT2: failed to allocate fs structure\n");
        return NULL;
    }

    memset(fs, 0, sizeof(ext2_fs_t));
    fs->dev = dev;

    if (ext2_read_superblock(fs) < 0) {
        kfree(fs);
        return NULL;
    }

    if (ext2_read_group_desc_table(fs) < 0) {
        kfree(fs);
        return NULL;
    }

    fs->cache_size = EXT2_CACHE_SIZE;
    fs->block_cache = kmalloc(sizeof(ext2_cache_entry_t) * EXT2_CACHE_SIZE);
    if (!fs->block_cache) {
        kfree(fs->group_desc_table);
        kfree(fs);
        return NULL;
    }

    for (uint32_t i = 0; i < EXT2_CACHE_SIZE; i++) {
        fs->block_cache[i].data = kmalloc(fs->block_size);
        if (!fs->block_cache[i].data) {
            for (uint32_t j = 0; j < i; j++) {
                kfree(fs->block_cache[j].data);
            }
            kfree(fs->block_cache);
            kfree(fs->group_desc_table);
            kfree(fs);
            return NULL;
        }
        fs->block_cache[i].valid = false;
        fs->block_cache[i].dirty = false;
    }

    fs->mounted = true;

    printf("EXT2: initialized successfully (cache: %u blocks)\n", EXT2_CACHE_SIZE);
    return fs;
}

int ext2_unmount(ext2_fs_t *fs) {
    if (!fs) return -1;

    ext2_flush_cache(fs);

    for (uint32_t i = 0; i < fs->cache_size; i++) {
        kfree(fs->block_cache[i].data);
    }
    kfree(fs->block_cache);
    kfree(fs->group_desc_table);
    kfree(fs);

    return 0;
}