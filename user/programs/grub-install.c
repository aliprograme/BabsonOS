#include "stdint.h"

#define O_RDONLY 0
#define O_RDWR   0

extern int sys_open(const char* path, int flags);
extern int sys_write(int fd, const void* buf, int size);
extern int sys_read(int fd, char* buf, int size);
extern int sys_close(int fd);
extern void sys_print(const char* str);
extern int sys_lseek(int fd, int offset, int whence);

static void local_memset(void *dest, uint8_t val, uint32_t count) {
    uint8_t *d = (uint8_t *)dest;
    for (uint32_t i = 0; i < count; i++) d[i] = val;
}

static void local_memcpy(void *dest, const void *src, uint32_t count) {
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    for (uint32_t i = 0; i < count; i++) d[i] = s[i];
}

// Move large buffer out of stack to avoid Page Fault
static uint8_t core_buffer[128 * 1024]; 

int main(int argc, char **argv) {
    if (argc < 2) {
        sys_print("Usage: grub-install <device>\n");
        sys_print("Example: grub-install /dev/hda\n");
        return -1;
    }

    const char *device = argv[1];
    const char *boot_img_path = "/tarfs/boot/grub/boot.img";
    const char *core_img_path = "/tarfs/boot/grub/core.img";

    // 1. Read boot.img (Stage 1)
    int fd_boot = sys_open(boot_img_path, O_RDONLY);
    if (fd_boot < 0) {
        sys_print("Error: Could not open boot.img at ");
        sys_print(boot_img_path);
        sys_print("\n");
        return -1;
    }
    uint8_t boot_sector[512];
    sys_read(fd_boot, boot_sector, 512);
    sys_close(fd_boot);

    // 2. Read core.img (Stage 2)
    int fd_core = sys_open(core_img_path, O_RDONLY);
    if (fd_core < 0) {
        sys_print("Error: Could not open core.img at ");
        sys_print(core_img_path);
        sys_print("\n");
        return -1;
    }
    
    int core_size = sys_read(fd_core, core_buffer, sizeof(core_buffer));
    sys_close(fd_core);

    if (core_size <= 0) {
        sys_print("Error: core.img is empty or read error\n");
        return -1;
    }

    // 3. Prepare MBR on target device
    int fd_dest = sys_open(device, O_RDWR);
    if (fd_dest < 0) {
        sys_print("Error: Could not open target device\n");
        return -1;
    }

    uint8_t existing_mbr[512];
    sys_read(fd_dest, existing_mbr, 512);

    // Preserve partition table (bytes 446-510) and signature (510-512)
    local_memcpy(boot_sector + 446, existing_mbr + 446, 64);
    boot_sector[510] = 0x55;
    boot_sector[511] = 0xAA;

    // 4. Write Stage 1 to Sector 0
    sys_lseek(fd_dest, 0, 0);
    sys_write(fd_dest, boot_sector, 512);

    // 5. Write Stage 2 to Sector 1 onwards
    sys_print("Writing GRUB core.img to post-MBR gap...\n");
    sys_lseek(fd_dest, 512, 0);
    int written = sys_write(fd_dest, core_buffer, core_size);
    
    sys_close(fd_dest);

    if (written != core_size) {
        sys_print("Error: Failed to write core.img fully\n");
        return -1;
    }

    sys_print("GRUB installation successful!\n");
    return 0;
}
