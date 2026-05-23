#include "exec.h"
#include "tarfs.h"
#include "task.h"
#include "memory.h"
#include "stdio.h"
#include "util.h"

int run_program(const char* filename) {
    uint32_t file_size = 0;

    char* program_bytes = tarfs_cat(filename, &file_size);

    if (!program_bytes || file_size == 0) {
        printf("[LOADER ERROR]: File not found: %s\n", filename);
        return 0;
    }

    // 1. CREATE NEW ADDRESS SPACE
    uint32_t* user_page_dir = memCreatePageDir();

    if (!user_page_dir) {
        printf("[LOADER ERROR]: No free page directories\n");
        return 0;
    }

    // We MUST switch to the new page directory to map and copy code into it
    uint32_t* old_pd = memGetCurrentPageDir();
    memChangePageDir(user_page_dir);

    // 2. ALLOCATE USER CODE PAGE
    uint32_t code_phys = pmmAllocPageFrame();
    uint32_t code_virt = 0x00400000;
    
    memMapPage(code_virt, code_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);

    // Now we can copy because code_virt is mapped in the current directory
    memcpy((void*)code_virt, program_bytes, file_size);

    // 3. CREATE USER STACK
    uint32_t stack_phys = pmmAllocPageFrame();
    uint32_t stack_virt = 0xBFFFE000; // Top of stack will be 0xBFFFF000

    memMapPage(stack_virt, stack_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);

    // Switch back to the previous address space
    memChangePageDir(old_pd);

    // 4. CREATE TASK (IMPORTANT: PASS PAGE DIR)
    Task *t = createUserTaskWithPageDir(
        (void(*)(void))code_virt,
        user_page_dir,
        stack_virt + 4096
    );

    uint32_t pd_phys = ((uint32_t)user_page_dir) - KERNEL_START;
    printf("[LOADER]: Program '%s' loaded. User PageDir (CR3): 0x%x\n", filename, pd_phys);
    printf("[LOADER]: Loaded '%s' (%d bytes) into address 0x%x (USER MODE)\n", filename, file_size, code_virt);
    printf("[LOADER]: User stack set up at virtual address 0x%x\n", stack_virt);
    printf("[LOADER]: User task for heap block address'%p' \n", t);

    return t->id;
}
