#include "multiboot.h"
#include "stdio.h"
#include "util.h"
#include "memory.h"

extern uint32_t _kernel_start;
extern uint32_t _kernel_end;
extern uint32_t initial_page_dir[1024];

static uint32_t pageFrameMin;
static uint32_t pageFrameMax;
static uint32_t totalAlloc;
int mem_num_vpages;

#define NUM_PAGES_DIRS 256
#define NUM_PAGE_FRAMES (0x100000000 / 0x1000)

uint8_t physicalMemoryBitmap[NUM_PAGE_FRAMES / 8]; 

// Allocate our clean, final kernel page directory and tables
static uint32_t kernel_pagedir[1024] __attribute__((aligned(4096)));
static uint32_t kernel_pagetables[4][1024] __attribute__((aligned(4096)));

static uint32_t pageDirs[NUM_PAGES_DIRS][1024] __attribute__((aligned(4096)));
static uint8_t pageDirUsed[NUM_PAGES_DIRS];

void pmm_init(uint32_t memLow, uint32_t memHigh){
    pageFrameMin = CEIL_DIV(memLow, 0x1000);
    pageFrameMax = memHigh / 0x1000;
    totalAlloc = 0;

    memset(physicalMemoryBitmap, 0, sizeof(physicalMemoryBitmap));
}

uint32_t* memGetCurrentPageDir(){
    uint32_t pd;
    asm volatile("mov %%cr3, %0" : "=r"(pd));
    pd += KERNEL_START;
    return (uint32_t*) pd;
}

void memChangePageDir(uint32_t* pd){
    uint32_t pd_phys = ((uint32_t)pd) - KERNEL_START;
    asm volatile("mov %0, %%cr3" :: "r"(pd_phys) : "memory");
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

void memMapPage(uint32_t virutalAddr, uint32_t physAddr, uint32_t flags){
    uint32_t pdIndex = virutalAddr >> 22;
    uint32_t ptIndex = (virutalAddr >> 12) & 0x3FF;
    
    uint32_t* pageDir = REC_PAGEDIR;
    uint32_t* pt = REC_PAGETABLE(pdIndex);

    if (!(pageDir[pdIndex] & PAGE_FLAG_PRESENT)){
        uint32_t ptPAddr = pmmAllocPageFrame();
        pageDir[pdIndex] = ptPAddr | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | PAGE_FLAG_OWNER | flags;
        invalidate(virutalAddr);

        for (uint32_t i = 0; i < 1024; i++){
            pt[i] = 0;
        }
    }

    pt[ptIndex] = physAddr | PAGE_FLAG_PRESENT | flags;
    mem_num_vpages++;
    invalidate(virutalAddr);
}

void memSetupCleanPaging(void) {
    // Clear out our new cleanly allocated directory
    memset(kernel_pagedir, 0, sizeof(kernel_pagedir));

    // Map the initial identity region (First 4 MiB) into our new directory structure
    // This keeps the early instruction pipelines running perfectly during switchover
    uint32_t pt0_phys = ((uint32_t)kernel_pagetables[0]) - KERNEL_START;
    kernel_pagedir[0] = pt0_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;

    for (uint32_t i = 0; i < 1024; i++) {
        kernel_pagetables[0][i] = (i * 0x1000) | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;
    }

    // Now cleanly map the higher-half kernel space (12 MiB total across indices 768, 769, 770)
    for (uint32_t t = 1; t < 4; t++) {
        uint32_t pdIndex = 767 + t;
        uint32_t pt_phys = ((uint32_t)kernel_pagetables[t]) - KERNEL_START;
        uint32_t phys_offset = (t - 1) * 0x400000;

        kernel_pagedir[pdIndex] = pt_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | PAGE_FLAG_OWNER;

        for (uint32_t i = 0; i < 1024; i++) {
            kernel_pagetables[t][i] = (phys_offset + i * 0x1000) | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;
        }
    }

    // Explicitly configure our recursive mapping mechanism at index 1023
    uint32_t kpd_phys = ((uint32_t)kernel_pagedir) - KERNEL_START;
    kernel_pagedir[1023] = kpd_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;

    // Load the immaculate new 4 KiB structures straight into the CPU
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
    asm volatile("invlpg %0" :: "m"(*(char*)vaddr));
}