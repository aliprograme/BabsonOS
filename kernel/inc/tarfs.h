#ifndef TARFS_H
#define TARFS_H

#include "stdint.h"
#include "vfs.h"

// A standard TAR file header is exactly 512 bytes long.
// Fields are stored as null-terminated ASCII octal strings!
typedef struct {
    char name[100];     // File name
    char mode[8];       // File permissions
    char uid[8];        // Owner user ID
    char gid[8];        // Owner group ID
    char size[12];      // File size in ASCII Octal
    char mtime[12];     // Modification time
    char chksum[8];     // Header checksum
    char typeflag;      // File type ('0' = regular file, '5' = directory)
    char linkname[100]; // Link target name
    char magic[6];      // Magic string "ustar"
    char version[2];    // Version
    char uname[32];     // Owner user name
    char gname[32];     // Owner group name
    char devmajor[8];   // Device major number
    char devminor[8];   // Device minor number
    char prefix[155];   // Prefix for long filenames.
    char padding[12];   // Pad out to exactly 512 bytes.
} __attribute__((packed)) TarHeader;

// Public Driver Functions
void initTarfs(uint32_t physical_start, uint32_t physical_end);
void tarfs_list_files(void);
char* tarfs_cat(const char* filename, uint32_t* out_size);

// VFS Integration
fs_node_t *init_tarfs_vfs(void);

#endif