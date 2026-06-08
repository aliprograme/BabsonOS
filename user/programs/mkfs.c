#include "stdint.h"

#define O_RDWR 0

// Native system call wrappers
extern int sys_open(const char* path, int flags);
extern int sys_write(int fd, const void* buf, int size);
extern int sys_read(int fd, char* buf, int size);
extern int sys_close(int fd);
extern void sys_print(const char* str);
extern int sys_lseek(int fd, int offset, int whence);
extern uint32_t sys_get_dev_size(const char *path);

// --- EXT2 Configuration Constants ---
#define EXT2_SUPER_MAGIC 0xEF53
#define EXT2_VALID_FS    1
#define EXT2_ERRORS_RES  1

#define EXT2_S_IFDIR     0x4000
#define EXT2_S_IRWXU     0x01C0
#define EXT2_S_IRWXG     0x0038
#define EXT2_S_IRWXO     0x0007

// --- EXT2 Structural Anatomies ---
struct ext2_superblock {
    uint32_t s_inodes_count;       
    uint32_t s_blocks_count;       
    uint32_t s_r_blocks_count;     
    uint32_t s_free_blocks_count;  
    uint32_t s_free_inodes_count;  
    uint32_t s_first_data_block;   
    uint32_t s_log_block_size;     
    uint32_t s_log_frag_size;      
    uint32_t s_blocks_per_group;   
    uint32_t s_frags_per_group;    
    uint32_t s_inodes_per_group;   
    uint32_t s_mtime;              
    uint32_t s_wtime;              
    uint16_t s_mnt_count;          
    uint16_t s_max_mnt_count;      
    uint16_t s_magic;              
    uint16_t s_state;              
    uint16_t s_errors;             
    uint16_t s_minor_rev_level;    
    uint32_t s_lastcheck;          
    uint32_t s_checkinterval;      
    uint32_t s_creator_os;         
    uint32_t s_rev_level;          
    uint16_t s_def_resuid;         
    uint16_t s_def_resgid;         
    uint8_t  reserved[760];        
} __attribute__((packed));

struct ext2_group_desc {
    uint32_t bg_block_bitmap;      
    uint32_t bg_inode_bitmap;      
    uint32_t bg_inode_table;       
    uint16_t bg_free_blocks_count; 
    uint16_t bg_free_inodes_count; 
    uint16_t bg_used_dirs_count;   
    uint16_t bg_pad;
    uint8_t  bg_reserved[12];      
} __attribute__((packed));

struct ext2_inode {
    uint16_t i_mode;               
    uint16_t i_uid;                
    uint32_t i_size;               
    uint32_t i_atime;              
    uint32_t i_ctime;              
    uint32_t i_mtime;              
    uint32_t i_dtime;              
    uint16_t i_gid;                
    uint16_t i_links_count;        
    uint32_t i_blocks;             
    uint32_t i_flags;              
    uint32_t i_osd1;               
    uint32_t i_block[15];          
    uint32_t i_generation;         
    uint32_t i_file_acl;           
    uint32_t i_dir_acl;            
    uint32_t i_faddr;              
    uint8_t  i_osd2[12];           
} __attribute__((packed));

struct ext2_dir_entry {
    uint32_t inode;                
    uint16_t rec_len;              
    uint8_t  name_len;             
    uint8_t  file_type;            
    char     name[255];            
} __attribute__((packed));

// Freestanding memory helpers
static void local_memset(void *dest, uint8_t val, uint32_t count) {
    uint8_t *d = (uint8_t *)dest;
    for (uint32_t i = 0; i < count; i++) d[i] = val;
}

static void local_memcpy(void *dest, const void *src, uint32_t count) {
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    for (uint32_t i = 0; i < count; i++) d[i] = s[i];
}

static void print_num(uint32_t num) {
    char buf[12];
    int i = 10;
    buf[11] = '\0';
    if (num == 0) {
        sys_print("0");
        return;
    }
    while (num > 0 && i >= 0) {
        buf[i--] = (char)('0' + (num % 10));
        num /= 10;
    }
    sys_print(&buf[i + 1]);
}

static int get_menu_selection() {
    char input_buf[16];
    local_memset(input_buf, 0, 16);
    int bytes = sys_read(0, input_buf, 15);
    if (bytes <= 0) return -1;
    for (int i = 0; i < bytes; i++) {
        if (input_buf[i] >= '0' && input_buf[i] <= '9') {
            return input_buf[i] - '0';
        }
    }
    return -1;
}

static uint8_t fs_buffer[4096 * 6]; 

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    sys_print("\n============================================\n");
    sys_print("    BabsonOS Interactive Storage Formatter   \n");
    sys_print("============================================\n\n");

    sys_print("Select target partition to format:\n");
    sys_print("  1) /dev/hda1\n");
    sys_print("  2) /dev/hda2\n");
    sys_print("  3) /dev/hda3\n");
    sys_print("  4) /dev/hda4\n");
    sys_print("Choose option (1-4): ");
    
    int part_choice = get_menu_selection();
    const char *target_partition = "";
    if (part_choice == 1)      target_partition = "/dev/hda1";
    else if (part_choice == 2) target_partition = "/dev/hda2";
    else if (part_choice == 3) target_partition = "/dev/hda3";
    else if (part_choice == 4) target_partition = "/dev/hda4";
    else {
        sys_print("\n[MKFS ERROR]: Invalid partition selection.\n");
        return -1;
    }

    sys_print("\n\nSelect filesystem layout type:\n");
    sys_print("  1) EXT2 (Native BabsonOS Filesystem Driver)\n");
    sys_print("  2) FAT32 (Legacy MS-DOS Compatibility Layer)\n");
    sys_print("Choose option (1-2): ");

    int fs_choice = get_menu_selection();
    if (fs_choice != 1 && fs_choice != 2) {
        sys_print("\n[MKFS ERROR]: Invalid filesystem selection profile.\n");
        return -1;
    }

    uint32_t total_sectors = sys_get_dev_size(target_partition);
    if (total_sectors == 0) {
        sys_print("[MKFS ERROR]: Could not detect partition size.\n");
        return -1;
    }
    sys_print("Detected partition size: ");
    print_num(total_sectors);
    sys_print(" sectors\n");

    if (fs_choice == 1) {
        sys_print("\n\n[MKFS]: Preparing target logical node: ");
        sys_print(target_partition);
        sys_print(" with EXT2 (4KB blocks)...\n");

        int fd = sys_open(target_partition, O_RDWR);
        if (fd < 0) {
            sys_print("[MKFS ERROR]: Failed to establish channel to partition target.\n");
            return -1;
        }
        
        local_memset(fs_buffer, 0, sizeof(fs_buffer));

        uint32_t total_blocks = total_sectors / 8; 

        struct ext2_superblock *sb = (struct ext2_superblock *)(&fs_buffer[1024]);
        sb->s_inodes_count = 1024;               
        sb->s_blocks_count = total_blocks;              
        sb->s_r_blocks_count = 0;
        sb->s_free_blocks_count = total_blocks - 6;     
        sb->s_free_inodes_count = 1024 - 11;     
        sb->s_first_data_block = 0;             
        sb->s_log_block_size = 2;               
        sb->s_log_frag_size = 2;                
        sb->s_blocks_per_group = 32768;          
        sb->s_frags_per_group = 32768;
        sb->s_inodes_per_group = 1024;
        sb->s_magic = EXT2_SUPER_MAGIC;         
        sb->s_state = EXT2_VALID_FS;
        sb->s_errors = EXT2_ERRORS_RES;
        sb->s_rev_level = 0;                    

        struct ext2_group_desc *bg = (struct ext2_group_desc *)(&fs_buffer[4096 * 1]);
        bg->bg_block_bitmap = 2;                
        bg->bg_inode_bitmap = 3;                
        bg->bg_inode_table = 4;                 
        bg->bg_free_blocks_count = sb->s_free_blocks_count;
        bg->bg_free_inodes_count = sb->s_free_inodes_count;
        bg->bg_used_dirs_count = 1;             

        fs_buffer[4096 * 2 + 0] = 0x3F; 

        fs_buffer[4096 * 3 + 0] = 0xFF;
        fs_buffer[4096 * 3 + 1] = 0x07;

        struct ext2_inode *inode_table = (struct ext2_inode *)(&fs_buffer[4096 * 4]);
        struct ext2_inode *root_inode = &inode_table[1]; 
        
        root_inode->i_mode = EXT2_S_IFDIR | EXT2_S_IRWXU | EXT2_S_IRWXG | EXT2_S_IRWXO; 
        root_inode->i_uid = 0;                  
        root_inode->i_size = 4096;              
        root_inode->i_links_count = 2;          
        root_inode->i_blocks = 8;               
        root_inode->i_block[0] = 5;             

        sys_print("[MKFS]: Committing file system structures to disk target...\n");
        sys_write(fd, fs_buffer, 4096 * 5);

        local_memset(fs_buffer, 0, 4096);
        uint8_t *dir_block = fs_buffer;
        uint32_t dir_offset = 0;

        struct ext2_dir_entry *dot = (struct ext2_dir_entry *)(dir_block + dir_offset);
        dot->inode = 2;                         
        dot->rec_len = 12;                      
        dot->name_len = 1;
        dot->file_type = 2;                     
        dot->name[0] = '.';
        dir_offset += dot->rec_len;

        struct ext2_dir_entry *dotdot = (struct ext2_dir_entry *)(dir_block + dir_offset);
        dotdot->inode = 2;                      
        dotdot->rec_len = 4096 - 12;            
        dotdot->name_len = 2;
        dotdot->file_type = 2;
        dotdot->name[0] = '.';
        dotdot->name[1] = '.';
        
        sys_write(fd, fs_buffer, 4096);
        sys_close(fd);

        sys_print("[SUCCESS]: EXT2 file system compiled and written out cleanly.\n");
    } else if (fs_choice == 2) {
        sys_print("\n\n[MKFS]: Preparing target logical node: ");
        sys_print(target_partition);
        sys_print(" with FAT32...\n");

        int fd = sys_open(target_partition, O_RDWR);
        if (fd < 0) {
            sys_print("[MKFS ERROR]: Failed to establish channel to partition target.\n");
            return -1;
        }

        uint8_t sector[512];
        local_memset(sector, 0, 512);

        sector[0] = 0xEB; sector[1] = 0x3C; sector[2] = 0x90; 
        local_memcpy(&sector[3], "MSDOS5.0", 8);
        
        *(uint16_t*)&sector[11] = 512;  
        sector[13] = 8; // 8 sectors per cluster (4KB)
        *(uint16_t*)&sector[14] = 32;   
        sector[16] = 2;                
        *(uint16_t*)&sector[17] = 0;    
        *(uint16_t*)&sector[19] = 0;    
        sector[21] = 0xF8;             
        *(uint16_t*)&sector[22] = 0;    
        *(uint32_t*)&sector[32] = total_sectors; 
        
        uint32_t fat_size = (total_sectors / (8 * 128)) + 1;
        *(uint32_t*)&sector[36] = fat_size;  
        *(uint32_t*)&sector[44] = 2;    
        *(uint16_t*)&sector[48] = 1;    
        *(uint16_t*)&sector[50] = 6;    
        sector[66] = 0x29;             
        *(uint32_t*)&sector[67] = 0x12345678; 
        local_memcpy(&sector[71], "NO NAME    ", 11);
        local_memcpy(&sector[82], "FAT32   ", 8);
        sector[510] = 0x55; sector[511] = 0xAA;

        sys_write(fd, sector, 512);

        sys_lseek(fd, 6 * 512, 0);
        sys_write(fd, sector, 512);

        local_memset(sector, 0, 512);
        *(uint32_t*)&sector[0] = 0x0FFFFFF8; 
        *(uint32_t*)&sector[4] = 0x0FFFFFFF; 
        *(uint32_t*)&sector[8] = 0x0FFFFFFF; 

        sys_print("[MKFS]: Initializing FAT tables...\n");
        sys_lseek(fd, 32 * 512, 0); 
        sys_write(fd, sector, 512);
        sys_lseek(fd, (32 + fat_size) * 512, 0);
        sys_write(fd, sector, 512);

        sys_close(fd);
        sys_print("[SUCCESS]: FAT32 file system compiled and written out cleanly.\n");
    }
    return 0;
}
