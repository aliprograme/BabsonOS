#include "tarfs.h"
#include "task.h"
#include "memory.h"
#include "stdio.h"
#include "util.h"
#include "vfs.h"

int run_program(const char* filename) {
    // 1. OPEN VIA VFS
    int fd = vfs_open(filename, 0);
    if (fd == -1) {
        printf("[LOADER ERROR]: File not found: %s\n", filename);
        return 0;
    }

    // Get file info from the FD table (we know it's there because open succeeded)
    File *f = currentTask->fd_table[fd];
    uint32_t file_size = f->node->length;

    // 2. CREATE NEW ADDRESS SPACE
    uint32_t* user_page_dir = memCreatePageDir();

    if (!user_page_dir) {
        printf("[LOADER ERROR]: No free page directories\n");
        vfs_close(fd);
        return 0;
    }

    // We MUST switch to the new page directory to map and copy code into it
    uint32_t* old_pd = memGetCurrentPageDir();
    memChangePageDir(user_page_dir);

    // 3. ALLOCATE USER CODE PAGES (as many as needed)
    uint32_t num_pages = (file_size + 4095) / 4096;
    uint32_t code_virt = 0x00400000;
    
    for (uint32_t i = 0; i < num_pages; i++) {
        uint32_t phys = pmmAllocPageFrame();
        memMapPage(code_virt + (i * 4096), phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
    }

    // Now we can copy because code_virt is mapped in the current directory
    // We use vfs_read to load it directly into user memory!.
    vfs_read(fd, (uint8_t*)code_virt, file_size);

    // 4. CREATE USER STACK
    uint32_t stack_phys = pmmAllocPageFrame();
    uint32_t stack_virt = 0xBFFFE000; // Top of stack will be 0xBFFFF000

    memMapPage(stack_virt, stack_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);

    // Switch back to the previous address space
    memChangePageDir(old_pd);

    // 5. CREATE TASK (IMPORTANT: PASS PAGE DIR)
    Task *t = createUserTaskWithPageDir(
        (void(*)(void))code_virt,
        user_page_dir,
        stack_virt + 4096
    );
    

    vfs_close(fd);

    uint32_t pd_phys = ((uint32_t)user_page_dir) - KERNEL_START;
    printf("[LOADER]: Program '%s' loaded. User PageDir (CR3): 0x%x\n", filename, pd_phys);
    printf("[LOADER]: Loaded '%s' (%d bytes) into address 0x%x (USER MODE)\n", filename, file_size, code_virt);
    printf("[LOADER]: User stack set up at virtual address 0x%x\n", stack_virt);

    return t->id;
}