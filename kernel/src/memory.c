#include "multiboot.h"
#include "stdio.h"
#include "util.h"
#include "memory.h"

extern uint32_t _kernel_start; // Defined in the linker script, marks the start of the kernel in virtual memory
extern uint32_t _kernel_end; // Defined in the linker script, marks the end of the kernel in virtual memory
extern uint32_t initial_page_dir[1024]; // Defined in the linker script, this is the initial page directory set up by the bootloader for identity mapping during early boot

static uint32_t pageFrameMin; // The first page frame number that is safe to allocate (calculated from the end of the kernel and any reserved areas)

static uint32_t pageFrameMax; // The last page frame number that is safe to allocate (calculated from the total physical memory size)

static uint32_t totalAlloc; // A simple counter to track how many page frames have been allocated, useful for debugging and monitoring memory usage

int mem_num_vpages; // A global counter to track the total number of virtual pages currently mapped, which can be useful for monitoring and debugging virtual memory usage

#define NUM_PAGES_DIRS 256 // We will support up to 256 separate page directories for different processes or contexts, which allows for a large number of isolated address spaces while still keeping our memory usage efficient. Each page directory can map up to 4 GiB of virtual memory, so with 256 directories we can support a very large number of processes or threads with their own address spaces if needed.

#define NUM_PAGE_FRAMES (0x100000000 / 0x1000) // Total number of page frames in a 4 GiB address space with 4 KiB pages. This is calculated as the total addressable memory (4 GiB) divided by the size of each page (4 KiB), resulting in 1,048,576 page frames. This constant is used to size our bitmap for tracking physical memory usage.

uint8_t physicalMemoryBitmap[NUM_PAGE_FRAMES / 8]; // A bitmap to track the allocation status of each physical page frame. Each bit represents one page frame, where a value of 0 indicates that the frame is free and a value of 1 indicates that the frame is allocated. Since we have 1,048,576 page frames, we need 1,048,576 bits to track them, which is 131,072 bytes (or 128 KiB) of memory for the bitmap. This allows us to efficiently manage physical memory without needing large data structures.

// Allocate our clean, final kernel page directory and tables
static uint32_t kernel_pagedir[1024] __attribute__((aligned(4096))); // We need 4 page tables to cover the first 12 MiB of memory (3 for the higher half kernel space and 1 for the initial identity mapping), and each page table has 1024 entries. The __attribute__((aligned(4096))) ensures that these structures are aligned on 4 KiB boundaries, which is a requirement for page directories and page tables in x86 architecture. This alignment allows the CPU to properly access these structures when performing address translation during paging operations.

static uint32_t kernel_pagetables[4][1024] __attribute__((aligned(4096))); // We have 4 page tables to cover the first 12 MiB of memory (3 for the higher half kernel space and 1 for the initial identity mapping), and each page table has 1024 entries. The __attribute__((aligned(4096))) ensures that these structures are aligned on 4 KiB boundaries, which is a requirement for page directories and page tables in x86 architecture. This alignment allows the CPU to properly access these structures when performing address translation during paging operations.

static uint32_t pageDirs[NUM_PAGES_DIRS][1024] __attribute__((aligned(4096))); // We have a 2D array to hold up to NUM_PAGES_DIRS separate page directories, each with 1024 entries. This allows us to manage multiple page directories for different processes or contexts if needed. The __attribute__((aligned(4096))) ensures that each page directory is aligned on a 4 KiB boundary, which is a requirement for page directories in x86 architecture. This alignment allows the CPU to properly access these structures when performing address translation during paging operations.

static uint8_t pageDirUsed[NUM_PAGES_DIRS]; // A simple array to track which of the page directories in our pageDirs array are currently in use. Each entry corresponds to a page directory, where a value of 0 indicates that the directory is free and a value of 1 indicates that it is currently allocated for use. This allows us to efficiently manage our pool of page directories without needing complex data structures.

void pmm_init(uint32_t memLow, uint32_t memHigh){
    pageFrameMin = CEIL_DIV(memLow, 0x1000); // Calculate the minimum page frame number by dividing the starting physical address of available memory (memLow) by the size of a page (0x1000 or 4096 bytes). The CEIL_DIV macro ensures that if memLow is not already aligned to a page boundary, we round up to the next page frame number to avoid allocating memory that is still in use by the kernel or reserved areas. e.g., if memLow is 0x1234, CEIL_DIV(0x1234, 0x1000) would give us 2, meaning the first usable page frame starts at 0x2000. This ensures that we only allocate page frames that are safely above the kernel and any reserved memory regions.

    pageFrameMax = memHigh / 0x1000; // Calculate the maximum page frame number by dividing the total size of physical memory (memHigh) by the size of a page (0x1000 or 4096 bytes). This gives us the total number of page frames available in the system. For example, if memHigh is 0x40000000 (1 GiB), then pageFrameMax would be 0x40000000 / 0x1000 = 0x40000, meaning there are 262,144 page frames available in total. This sets an upper limit on the page frames we can allocate, ensuring we don't try to allocate beyond the physical memory available in the system.
    
    totalAlloc = 0;

    memset(physicalMemoryBitmap, 0, sizeof(physicalMemoryBitmap)); // Clear the physical memory bitmap to mark all page frames as free. This initializes our tracking structure so that all bits are set to 0, indicating that no page frames are currently allocated. As we allocate page frames, we will set the corresponding bits to 1 to indicate that those frames are in use. This allows us to efficiently manage physical memory without needing complex data structures, and it provides a simple way to check the allocation status of any given page frame.
}

uint32_t* memGetCurrentPageDir(){
    uint32_t pd; // A variable to hold the physical address of the current page directory. We will read this value from the CR3 register, which is used by the CPU to store the physical address of the currently active page directory. This allows us to determine which page directory is currently in use by the CPU for address translation.

    asm volatile("mov %%cr3, %0" : "=r"(pd)); // Use inline assembly to read the value of the CR3 register into our pd variable. The "mov %%cr3, %0" instruction moves the value of CR3 into the output operand specified by %0, which is our pd variable. The "=r"(pd) syntax tells the compiler that we want to store the result in a general-purpose register and then move it into our pd variable. This allows us to get the physical address of the current page directory directly from the CPU's control register.

    pd += KERNEL_START; // Convert the physical address of the page directory to a virtual address by adding the KERNEL_START offset. Since our kernel is mapped into the higher half of the address space, we need to add this offset to get the correct virtual address that we can use to access the page directory in our code. This allows us to work with the page directory using virtual addresses, which is necessary since our code operates in a virtual memory environment.

    return (uint32_t*) pd; // Return the virtual address of the current page directory as a pointer to a uint32_t array. This allows us to access the entries of the page directory directly in our code, which is necessary for managing virtual memory and performing operations like mapping pages or changing page directory entries. By returning a pointer to the page directory, we can easily manipulate it as needed for our memory management tasks.
}

void memChangePageDir(uint32_t* pd){
    uint32_t pd_phys = ((uint32_t)pd) - KERNEL_START; // Convert the virtual address of the new page directory to a physical address by subtracting the KERNEL_START offset. Since our kernel is mapped into the higher half of the address space, we need to remove this offset to get the correct physical address that we can load into the CR3 register. This allows us to switch to the new page directory by providing the CPU with the correct physical address.

    asm volatile("mov %0, %%cr3" :: "r"(pd_phys) : "memory"); // Use inline assembly to load the new page directory's physical address into the CR3 register. The "mov %0, %%cr3" instruction moves the value of pd_phys into the CR3 register, which tells the CPU to switch to the new page directory for address translation. The ":: "r"(pd_phys)" syntax tells the compiler that we are using pd_phys as an input operand, and ": "memory"" indicates that this operation may have side effects on memory, preventing certain compiler optimizations that could interfere with our memory management operations. This allows us to effectively change the active page directory and update the CPU's view of virtual memory.
}

uint32_t memGetPageDirPhys(uint32_t* dir)
{
    return ((uint32_t)dir) - KERNEL_START;
}

void syncPageDirs(){
    for (int i = 0; i < NUM_PAGES_DIRS; i++){
        if (pageDirUsed[i]){
            uint32_t* pageDir = pageDirs[i];
            for (int j = 768; j < 1023; j++){
                pageDir[j] = kernel_pagedir[j] & ~PAGE_FLAG_OWNER;
            }
        }
    }
}

uint32_t pmmAllocPageFrame(){
    uint32_t start = pageFrameMin / 8 + ((pageFrameMin & 7) != 0 ? 1 : 0);
    uint32_t end = pageFrameMax / 8 - ((pageFrameMax & 7) != 0 ? 1 : 0);

    for (uint32_t b = start; b < end; b++){
        uint8_t byte = physicalMemoryBitmap[b];
        if (byte == 0xFF) continue;

        for (uint32_t i = 0; i < 8; i++){
            if (!((byte >> i) & 1)){
                byte |= (1 << i);
                physicalMemoryBitmap[b] = byte;
                totalAlloc++;
                return (b * 8 + i) * 0x1000;
            }
        }
    }
    return 0; 
}

void pmmFreePageFrame(uint32_t phys) {
    // 1. Convert the raw physical memory address to a page frame number (PFN)
    uint32_t frame = phys / 0x1000;

    // Safety check: Don't allow freeing frames below your min boundary or above max boundary
    if (frame < pageFrameMin || frame >= pageFrameMax) {
        return; 
    }

    // 2. Identify the exact tracking byte in the array
    uint32_t byteIdx = frame / 8;
    
    // 3. Identify the specific bit index inside that byte (0 to 7)
    uint32_t bitIdx = frame % 8;

    // 4. Create a bitmask where every bit is a 1 EXCEPT our target bit, which is 0
    // Example: If bitIdx is 2, (1 << 2) is 00000100. Tilde (~) makes it 11111011.
    uint32_t mask = ~(1 << bitIdx);

    // 5. Clear the bit using a bitwise AND operation
    physicalMemoryBitmap[byteIdx] &= mask;

    // 6. Decrement your allocation counter safely
    if (totalAlloc > 0) {
        totalAlloc--;
    }
}

// Internal core mapping function. 
// Maps a virtual address to a physical address in the CURRENTLY ACTIVE page directory.
void memMapPage(uint32_t virtualAddr, uint32_t physAddr, uint32_t flags){
    uint32_t pdIndex = virtualAddr >> 22;
    uint32_t ptIndex = (virtualAddr >> 12) & 0x3FF;
    
    // We use the Recursive Mapping addresses which only work for the ACTIVE directory
    uint32_t* pageDir = REC_PAGEDIR;
    uint32_t* pt = REC_PAGETABLE(pdIndex);

    if (!(pageDir[pdIndex] & PAGE_FLAG_PRESENT)){
        uint32_t ptPAddr = pmmAllocPageFrame();
        
        // PDE needs USER flag if any page in it is USER.
        pageDir[pdIndex] = ptPAddr | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | (flags & PAGE_FLAG_USER);
        
        // Invalidate the TLB for the page table's virtual address before zeroing it
        invalidate((uint32_t)pt);

        for (uint32_t i = 0; i < 1024; i++){
            pt[i] = 0;
        }

        // If we just mapped a kernel page table, update the master kernel_pagedir and sync others
        if (pdIndex >= 768 && pdIndex < 1023) {
            kernel_pagedir[pdIndex] = pageDir[pdIndex];
            syncPageDirs();
        }
    } else {
        // Ensure the USER flag is set on the directory entry if requested
        if (flags & PAGE_FLAG_USER) {
            pageDir[pdIndex] |= PAGE_FLAG_USER;
        }
    }

    pt[ptIndex] = physAddr | PAGE_FLAG_PRESENT | flags;
    mem_num_vpages++;
    invalidate(virtualAddr);
}

// Public API for mapping memory in ANY page directory.
void memMapPageInDir(uint32_t* pageDir,
                     uint32_t virtualAddr,
                     uint32_t physAddr,
                     uint32_t flags)
{
    uint32_t* currentDir = memGetCurrentPageDir();
    
    // If the target directory is already active, we can skip the expensive CR3 reload
    if (currentDir == pageDir) {
        memMapPage(virtualAddr, physAddr, flags);
        return;
    }

    // Otherwise, swap to the target directory temporarily
    memChangePageDir(pageDir);
    
    memMapPage(virtualAddr, physAddr, flags);

    // Swap back to the original directory
    memChangePageDir(currentDir);
}

uint32_t* memCreatePageDir() {
    // 1. Find a free page directory slot
    int idx = -1;

    for (int i = 0; i < NUM_PAGES_DIRS; i++) {
        if (!pageDirUsed[i]) {
            idx = i;
            pageDirUsed[i] = 1;
            break;
        }
    }

    if (idx == -1) {
        return NULL; // no free page directories
    }

    uint32_t* dir = pageDirs[idx];

    // 2. Clear entire page directory (especially user space)
    memset(dir, 0, 4096);

    // 3. Copy kernel space (768–1022) from the master kernel page directory
    for (int i = 768; i < 1023; i++) {
        dir[i] = kernel_pagedir[i];
    }

    // 4. Setup recursive mapping (1023)
    uint32_t phys = ((uint32_t)dir) - KERNEL_START;

    dir[1023] =
        phys |
        PAGE_FLAG_PRESENT |
        PAGE_FLAG_WRITE;

    // 6. Return virtual address of page directory
    return dir;
}

uint32_t* memClonePageDir(uint32_t* srcDir) {
    uint32_t* destDir = memCreatePageDir();
    if (!destDir) return NULL;

    uint32_t* currentDir = memGetCurrentPageDir();
    
    // Ensure we are working with the source directory's mappings
    if (currentDir != srcDir) memChangePageDir(srcDir);

    for (int i = 0; i < 768; i++) {
        uint32_t pde = srcDir[i];
        if (pde & PAGE_FLAG_PRESENT) {
            uint32_t* srcPT = (uint32_t*)REC_PAGETABLE(i);
            
            for (int j = 0; j < 1024; j++) {
                uint32_t pte = srcPT[j];
                if (pte & PAGE_FLAG_PRESENT) {
                    uint32_t vaddr = (i << 22) | (j << 12);
                    uint32_t flags = pte & 0xFFF;
                    
                    // Allocate new physical frame for the child
                    uint32_t childPhys = pmmAllocPageFrame();
                    
                    // Use a temporary kernel virtual address for copying
                    // 0xCFFFF000 is a safe bet in the higher-half kernel space
                    uint32_t temp_vaddr = 0xCFFFF000;
                    memMapPage(temp_vaddr, childPhys, PAGE_FLAG_WRITE);
                    
                    // Copy the data from the parent's page to the child's new frame
                    memcpy((void*)temp_vaddr, (void*)vaddr, 4096);
                    
                    // Map the new frame into the child's page directory
                    memMapPageInDir(destDir, vaddr, childPhys, flags);
                }
            }
        }
    }

    // Restore the original page directory if we changed it
    if (currentDir != srcDir) memChangePageDir(currentDir);
    
    return destDir;
}

void memFreePageDir(uint32_t* dir) {
    int idx = -1;
    for (int i = 0; i < NUM_PAGES_DIRS; i++) {
        if (pageDirs[i] == dir) {
            idx = i;
            break;
        }
    }

    if (idx == -1) return;

    uint32_t* oldDir = memGetCurrentPageDir();
    if (oldDir != dir) memChangePageDir(dir);

    for (int i = 0; i < 768; i++) {
        uint32_t pde = dir[i];
        if (pde & PAGE_FLAG_PRESENT) {
            uint32_t* pt = (uint32_t*)REC_PAGETABLE(i);
            for (int j = 0; j < 1024; j++) {
                if (pt[j] & PAGE_FLAG_PRESENT) {
                    pmmFreePageFrame(pt[j] & ~0xFFF);
                }
            }
            pmmFreePageFrame(pde & ~0xFFF);
        }
    }

    pageDirUsed[idx] = 0;
    if (oldDir != dir) memChangePageDir(oldDir);
}

void memSetupCleanPaging(void) {
    // Clear out our new cleanly allocated directory so all 1024 entries start as not-present and zeroed out
    memset(kernel_pagedir, 0, sizeof(kernel_pagedir));

    // Map the initial identity region (First 4 MiB) into our new directory structure
    // This keeps the early instruction pipelines running perfectly during switchover
    uint32_t pt0_phys = ((uint32_t)kernel_pagetables[0]) - KERNEL_START; // Convert the virtual address of our first page table to a physical address for the page directory entry

    kernel_pagedir[0] = pt0_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE; // Map the first page table into the first entry of the page directory with present and writable flags

    for (uint32_t i = 0; i < 1024; i++) {
        kernel_pagetables[0][i] = (i * 0x1000) | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE; // Identity map the first 4 MiB with present and writable flags
    }

    // Now cleanly map the higher-half kernel space (12 MiB total across indices 768, 769, 770)
    for (uint32_t t = 1; t < 4; t++) {
        uint32_t pdIndex = 767 + t;
        uint32_t pt_phys = ((uint32_t)kernel_pagetables[t]) - KERNEL_START; // Convert the virtual address of the t-th page table to a physical address for the page directory entry

        uint32_t phys_offset = (t - 1) * 0x400000; // Calculate the physical address offset for this page table (4 MiB per table) e.g., for t=1, offset is 0 MiB; for t=2, offset is 4 MiB; for t=3, offset is 8 MiB

        kernel_pagedir[pdIndex] = pt_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | PAGE_FLAG_OWNER; // Map the t-th page table into the appropriate entry of the page directory with present, writable, and owner flags

        for (uint32_t i = 0; i < 1024; i++) {
            kernel_pagetables[t][i] = (phys_offset + i * 0x1000) | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE; // Map the next 4 MiB chunk of physical memory into the page table with present and writable flags e.g., for t=1, this maps 0-4 MiB; for t=2, this maps 4-8 MiB; for t=3, this maps 8-12 MiB
        }
    }

    // Explicitly configure our recursive mapping mechanism at index 1023
    uint32_t kpd_phys = ((uint32_t)kernel_pagedir) - KERNEL_START; // Convert the virtual address of our kernel page directory to a physical address for the recursive mapping entry

    kernel_pagedir[1023] = kpd_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE; // Map the kernel page directory into its own last entry with present and writable flags to enable recursive mapping

    // Load the immaculate new 4 KiB structures straight into the CPU
    uint32_t kpd_phys_val = ((uint32_t)kernel_pagedir) - KERNEL_START;
    printf("[MEMORY]: Master Kernel Page Directory (CR3) at: 0x%x\n", kpd_phys_val);
    memChangePageDir(kernel_pagedir);

    // Disable PSE inside CR4 control register safely
    uint32_t cr4;
    asm volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 &= ~0x10; 
    asm volatile("mov %0, %%cr4" :: "r"(cr4));

    // Completely drop the unneeded identity mapping at entry 0
    kernel_pagedir[0] = 0;
    invalidate(0);
}

void initMemory(uint32_t memHigh, uint32_t physicalAllocStart) {
    mem_num_vpages = 0;

    // Initialize physical frames allocator safely targeting memory blocks *ABOVE* our active zones
    pmm_init(physicalAllocStart, memHigh);
    
    memset(pageDirs, 0, sizeof(pageDirs));
    memset(pageDirUsed, 0, sizeof(pageDirUsed));

    // Build cleaner 4 KiB page maps from scratch to avoid clobbering boot space
    memSetupCleanPaging();
}

void invalidate(uint32_t vaddr){
    asm volatile("invlpg %0" :: "m"(*(char*)vaddr)); // Use the INVLPG instruction to invalidate the TLB entry for the given virtual address. This ensures that any changes we make to page tables or page directory entries take effect immediately, as the CPU will be forced to re-read the page tables from memory the next time it accesses that virtual address. The "m"(*(char*)vaddr) syntax tells the compiler that we are using the memory operand at the specified virtual address, which is required for the INVLPG instruction to work correctly.
}

uint32_t pmmGetFreeFrames() {
    return pageFrameMax - totalAlloc;
}

uint32_t pmmGetTotalFrames() {
    return pageFrameMax;
}