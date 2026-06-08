#include "stdint.h"

#define O_RDWR 0 

// Map native BabsonOS system calls
extern int sys_open(const char* path, int flags);
extern int sys_write(int fd, const void* buf, int size);
extern int sys_read(int fd, char* buf, int size);
extern int sys_close(int fd);
extern void sys_print(const char* str);

// MBR structural types
struct mbr_partition {
    uint8_t  bootable;        
    uint8_t  start_chs[3];    
    uint8_t  sys_id;          
    uint8_t  end_chs[3];      
    uint32_t start_lba;       
    uint32_t sector_count;    
} __attribute__((packed));

struct master_boot_record {
    uint8_t              boot_code[446];   
    struct mbr_partition partitions[4];    
    uint16_t             signature;        
} __attribute__((packed));

// Local utilities since we are running freestanding in ring 3
static void local_memset(void *dest, uint8_t val, uint32_t count) {
    uint8_t *d = (uint8_t *)dest;
    for (uint32_t i = 0; i < count; i++) d[i] = val;
}

// Simple internal helper to print numbers using your raw sys_print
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

// Captures integer inputs from your shell input descriptor
static int get_int_input() {
    char input_buf[16];
    local_memset(input_buf, 0, 16);
    
    // Read from standard input (FD 0 usually mirrors keyboard input in standard ring 3 tasks)
    int bytes = sys_read(0, input_buf, 15);
    if (bytes <= 0) return 0;
    
    // Manual atoi translation
    int res = 0;
    for (int i = 0; i < bytes; i++) {
        if (input_buf[i] >= '0' && input_buf[i] <= '9') {
            res = res * 10 + (input_buf[i] - '0');
        } else if (input_buf[i] == '\n' || input_buf[i] == '\r') {
            break;
        }
    }
    return res;
}

int main(int argc, char **argv) {
    const char *device = "/dev/hda";
    if (argc >= 2) {
        device = argv[1];
    }

    sys_print("\n=== BabsonOS Interactive FDISK ===\n");
    sys_print("Target storage device: ");
    sys_print(device);
    sys_print("\nTotal capacity: 30 MB (61440 Sectors)\n\n");

    // 1. Prompt user for number of partitions
    sys_print("How many primary partitions would you like to create? (1-4): ");
    int num_parts = get_int_input();

    if (num_parts < 1 || num_parts > 4) {
        sys_print("[FDISK ERROR]: Invalid option. You can only create between 1 and 4 primary partitions.\n");
        return -1;
    }

    // 2. Initialize MBR Structure
    struct master_boot_record mbr;
    local_memset(&mbr, 0, sizeof(struct master_boot_record));
    mbr.signature = 0xAA55;

    // Track layout boundaries dynamically 
    uint32_t current_lba = 2048; // Starting offset (1 MB reserved cushion)
    const uint32_t max_sectors = 61440; // Total sectors in our 30 MB disk image

    // 3. Collect size properties for each partition block sequentially
    for (int i = 0; i < num_parts; i++) {
        sys_print("\nEnter size for Partition ");
        print_num(i + 1);
        sys_print(" in Megabytes (MB): ");
        
        int size_mb = get_int_input();
        if (size_mb <= 0) {
            sys_print("[ERROR]: Size must be greater than 0 MB.\n");
            return -1;
        }

        uint32_t sectors_needed = size_mb * 2048;

        // Boundary check to protect disk space integrity
        if (current_lba + sectors_needed > max_sectors) {
            sys_print("[FDISK ERROR]: Total sizes exceed disk capacity limit!\n");
            sys_print("Sectors remaining: ");
            print_num(max_sectors - current_lba);
            sys_print("\n");
            return -1;
        }

        // Configure partition struct properties
        mbr.partitions[i].bootable = 0x00;
        mbr.partitions[i].sys_id = 0x83; // Native Linux/EXT2 filesystem flag
        mbr.partitions[i].start_lba = current_lba;
        mbr.partitions[i].sector_count = sectors_needed;

        sys_print("-> Configured Part ");
        print_num(i + 1);
        sys_print(": Start LBA = ");
        print_num(current_lba);
        sys_print(", Sectors = ");
        print_num(sectors_needed);
        sys_print("\n");

        // Advance baseline pointer past the partition we just carved out
        current_lba += sectors_needed;
    }

    // 4. Open and write out back down to Sector 0
    sys_print("\nOpening block device to commit changes...\n");
    int fd = sys_open(device, O_RDWR);
    if (fd < 0) {
        sys_print("[FDISK ERROR]: Access to block interface denied.\n");
        return -1;
    }

    sys_print("Writing new partition layout configuration to Sector 0...\n");
    int written = sys_write(fd, &mbr, sizeof(struct master_boot_record));
    sys_close(fd);

    if (written != sizeof(struct master_boot_record)) {
        sys_print("[FDISK ERROR]: Critical block write error encountered.\n");
        return -1;
    }

    sys_print("[SUCCESS]: Partition table updated cleanly. Please reboot to reload structural tables!\n");
    return 0;
}