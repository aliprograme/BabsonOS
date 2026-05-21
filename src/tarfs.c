#include "tarfs.h"
#include "memory.h"
#include "stdio.h"
#include "kmalloc.h"
#include "util.h"

static uint32_t tarfs_virtual_start = 0xE0000000;
static uint32_t tarfs_size = 0;

// Helper: Convert ASCII Octal string to a normal integer
static uint32_t octal_to_int(const char *str, int size) {
    uint32_t result = 0;
    for (int i = 0; i < size && str[i] != '\0' && str[i] != ' '; i++) {
        result = result * 8 + (str[i] - '0');
    }
    return result;
}

// Simple string comparison helper
static int mystrcmp(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) return 1;
        a++; b++;
    }
    return (*a == *b) ? 0 : 1;
}

void initTarfs(uint32_t physical_start, uint32_t physical_end) {
    tarfs_size = physical_end - physical_start;
    uint32_t page_count = (tarfs_size + 4095) / 4096;

    // Map the ramdisk's physical frames into dedicated virtual address space
    for (uint32_t i = 0; i < page_count; i++) {
        uint32_t phys = physical_start + (i * 0x1000);
        uint32_t virt = tarfs_virtual_start + (i * 0x1000);
        memMapPage(virt, phys, 0); // Read-only is fine for a ramdisk!
    }

    printf("[TARFS]: Ramdisk mapped successfully (%d KB)\n", tarfs_size / 1024);
}

// List all files inside the loaded .tar archive (The 'ls' command backend)
void tarfs_list_files(void) {
    uint32_t address = tarfs_virtual_start;
    uint32_t end_address = tarfs_virtual_start + tarfs_size;

    while (address < end_address) {
        TarHeader* header = (TarHeader*)address;

        // If the filename is empty, we reached the end of the archive
        if (header->name[0] == '\0') {
            break;
        }

        // Verify the magic string if present (handles standard USTAR archives)
        if (header->magic[0] != '\0' && mystrcmp(header->magic, "ustar") != 0) {
            // If it doesn't match standard USTAR formatting, fallback gently
        }

        uint32_t file_size = octal_to_int(header->size, 12);
        
        // Print directory vs file indicator
        if (header->typeflag == '5') {
            printf("  [DIR]  %s\n", header->name);
        } else {
            printf("  [FILE] %s (%d bytes)\n", header->name, file_size);
        }

        // Advance past the 512-byte header + the file contents 
        // Tar archive files are padded to 512-byte boundaries
        address += 512 + ((file_size + 511) & ~511);
    }
}

// Look up a specific file and return a direct pointer to its contents
char* tarfs_cat(const char* filename, uint32_t* out_size) {
    uint32_t address = tarfs_virtual_start;
    uint32_t end_address = tarfs_virtual_start + tarfs_size;

    while (address < end_address) {
        TarHeader* header = (TarHeader*)address;

        if (header->name[0] == '\0') {
            break;
        }

        uint32_t file_size = octal_to_int(header->size, 12);

        if (mystrcmp(header->name, filename) == 0) {
            *out_size = file_size;
            // The file content lives exactly 512 bytes after the header start
            return (char*)(address + 512);
        }

        address += 512 + ((file_size + 511) & ~511);
    }

    return NULL; // File not found
}