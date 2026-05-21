#include "exec.h"
#include "tarfs.h"
#include "task.h"
#include "memory.h"
#include "stdio.h"
#include "util.h"

void run_program(const char* filename) {
    uint32_t file_size = 0;
    
    // 1. Locate the program binary using your specific tarfs_cat function
    char* program_bytes = tarfs_cat(filename, &file_size);

    if (program_bytes == NULL || file_size == 0) {
        printf("[LOADER ERROR]: Could not find program '%s' on TarFS!\n", filename);
        return;
    }

    // 2. Allocate a fresh physical page frame for the executable code
    uint32_t phys_page = pmmAllocPageFrame();
    
    // We can use 0x40000000 or any clean page-aligned virtual location.
    uint32_t virt_load_address = 0x40000000; 

    // Map the page with USER permissions so Ring 3 can access it
    memMapPage(virt_load_address, phys_page, PAGE_FLAG_WRITE | PAGE_FLAG_USER);

    // 3. Clear the allocated frame to zero out old memory leakage artifacts
    memset((void*)virt_load_address, 0, 4096);

    // 4. Copy the raw binary instructions out of TarFS into our new address execution page
    memcpy((void*)virt_load_address, program_bytes, file_size);
    printf("[LOADER]: Loaded '%s' (%d bytes) into address 0x%x (USER MODE)\n", filename, file_size, virt_load_address);

    // 5. Register the address space entry point directly into your circular scheduler queue
    void (*entry_point)(void) = (void (*)(void))virt_load_address;
    createUserTask(entry_point);
}