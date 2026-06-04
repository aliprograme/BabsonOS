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

static uint32_t kernel_pagedir[1024] __attribute__((aligned(4096)));
static uint32_t kernel_pagetables[4][1024] __attribute__((aligned(4096)));
static uint32_t pageDirs[NUM_PAGES_DIRS][1024] __attribute__((aligned(4096)));
static uint8_t pageDirUsed[NUM_PAGES_DIRS];

void pmm_init(uint32_t memLow, uint32_t memHigh)
{
    pageFrameMin = CEIL_DIV(memLow, 0x1000);
    pageFrameMax = memHigh / 0x1000;
    totalAlloc = 0;
    memset(physicalMemoryBitmap, 0, sizeof(physicalMemoryBitmap));
}

uint32_t *memGetCurrentPageDir()
{
    uint32_t pd;
    asm volatile("mov %%cr3, %0" : "=r"(pd));
    pd += KERNEL_START;
    return (uint32_t *)pd;
}

void memChangePageDir(uint32_t *pd)
{
    uint32_t pd_phys = ((uint32_t)pd) - KERNEL_START;
    asm volatile("mov %0, %%cr3" ::"r"(pd_phys) : "memory");
}

uint32_t memGetPageDirPhys(uint32_t *dir)
{
    return ((uint32_t)dir) - KERNEL_START;
}

void syncPageDirs()
{
    for (int i = 0; i < NUM_PAGES_DIRS; i++)
    {
        if (pageDirUsed[i])
        {
            uint32_t *pageDir = pageDirs[i];
            for (int j = 768; j < 1023; j++)
            {
                pageDir[j] = kernel_pagedir[j];
            }
        }
    }
}

uint32_t pmmAllocPageFrame()
{
    uint32_t start = CEIL_DIV(pageFrameMin, 8);
    uint32_t end = FLOOR_DIV(pageFrameMax, 8);
    if (pageFrameMax % 8 != 0)
        end--;

    for (uint32_t b = start; b < end; b++)
    {
        uint8_t byte = physicalMemoryBitmap[b];
        if (byte == 0xFF)
            continue;

        for (uint32_t i = 0; i < 8; i++)
        {
            if (!((byte >> i) & 1))
            {
                byte |= (1 << i);
                physicalMemoryBitmap[b] = byte;
                totalAlloc++;
                return (b * 8 + i) * 0x1000;
            }
        }
    }
    return 0;
}

void pmmFreePageFrame(uint32_t phys)
{
    uint32_t frame = phys / 0x1000;
    if (frame < pageFrameMin || frame >= pageFrameMax)
    {
        return;
    }
    uint32_t byteIdx = frame / 8;
    uint32_t bitIdx = frame % 8;
    uint32_t mask = ~(1 << bitIdx);
    physicalMemoryBitmap[byteIdx] &= mask;
    if (totalAlloc > 0)
    {
        totalAlloc--;
    }
}

void memMapPage(uint32_t virtualAddr, uint32_t physAddr, uint32_t flags)
{
    uint32_t pdIndex = virtualAddr >> 22;
    uint32_t ptIndex = (virtualAddr >> 12) & 0x3FF;

    uint32_t *pageDir = REC_PAGEDIR;
    uint32_t *pt = REC_PAGETABLE(pdIndex);

    if (!(pageDir[pdIndex] & PAGE_FLAG_PRESENT))
    {
        uint32_t ptPAddr = pmmAllocPageFrame();
        pageDir[pdIndex] = ptPAddr | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | (flags & PAGE_FLAG_USER);

        // Force CR3 reload to ensure the new PDE is visible for recursive mapping
        uint32_t cr3;
        asm volatile("mov %%cr3, %0" : "=r"(cr3));
        asm volatile("mov %0, %%cr3" ::"r"(cr3));

        for (uint32_t i = 0; i < 1024; i++)
        {
            pt[i] = 0;
        }
        if (pdIndex >= 768 && pdIndex < 1023)
        {
            kernel_pagedir[pdIndex] = pageDir[pdIndex];
            syncPageDirs();
        }
    }
    else
    {
        uint32_t update = 0;
        if ((flags & PAGE_FLAG_USER) && !(pageDir[pdIndex] & PAGE_FLAG_USER))
            update |= PAGE_FLAG_USER;
        if ((flags & PAGE_FLAG_WRITE) && !(pageDir[pdIndex] & PAGE_FLAG_WRITE))
            update |= PAGE_FLAG_WRITE;
        if (update)
        {
            pageDir[pdIndex] |= update;
            if (pdIndex >= 768 && pdIndex < 1023)
            {
                kernel_pagedir[pdIndex] = pageDir[pdIndex];
                syncPageDirs();
            }
        }
    }

    pt[ptIndex] = physAddr | PAGE_FLAG_PRESENT | flags;
    mem_num_vpages++;
    invalidate(virtualAddr);
}

void memMapPageInDir(uint32_t *pageDir,uint32_t virtualAddr, uint32_t physAddr, uint32_t flags)
{
    uint32_t *currentDir = memGetCurrentPageDir();
    if (currentDir == pageDir)
    {
        memMapPage(virtualAddr, physAddr, flags);
        return;
    }
    memChangePageDir(pageDir);
    memMapPage(virtualAddr, physAddr, flags);
    memChangePageDir(currentDir);
}

uint32_t *memCreatePageDir()
{
    int idx = -1;
    for (int i = 0; i < NUM_PAGES_DIRS; i++)
    {
        if (!pageDirUsed[i])
        {
            idx = i;
            pageDirUsed[i] = 1;
            break;
        }
    }
    if (idx == -1)
    {
        return NULL;
    }

    uint32_t *dir = pageDirs[idx];
    memset(dir, 0, 4096);

    for (int i = 768; i < 1023; i++)
    {
        dir[i] = kernel_pagedir[i];
    }

    uint32_t phys = ((uint32_t)dir) - KERNEL_START;
    dir[1023] = phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;

    return dir;
}

uint32_t *memClonePageDir(uint32_t *srcDir)
{
    uint32_t *destDir = memCreatePageDir();
    if (!destDir)
        return NULL;

    uint32_t *currentDir = memGetCurrentPageDir();
    if (currentDir != srcDir)
        memChangePageDir(srcDir);

    for (int i = 0; i < 768; i++)
    {
        uint32_t pde = srcDir[i];
        if (pde & PAGE_FLAG_PRESENT)
        {
            uint32_t *srcPT = (uint32_t *)REC_PAGETABLE(i);
            for (int j = 0; j < 1024; j++)
            {
                uint32_t pte = srcPT[j];
                if (pte & PAGE_FLAG_PRESENT)
                {
                    uint32_t vaddr = (i << 22) | (j << 12);
                    uint32_t flags = pte & 0xFFF;
                    uint32_t childPhys = pmmAllocPageFrame();
                    uint32_t temp_vaddr = 0xCFFFF000;
                    memMapPage(temp_vaddr, childPhys, PAGE_FLAG_WRITE);
                    memcpy((void *)temp_vaddr, (void *)vaddr, 4096);
                    memMapPageInDir(destDir, vaddr, childPhys, flags);
                }
            }
        }
    }

    if (currentDir != srcDir)
        memChangePageDir(currentDir);
    return destDir;
}

void memFreePageDir(uint32_t *dir)
{
    int idx = -1;
    for (int i = 0; i < NUM_PAGES_DIRS; i++)
    {
        if (pageDirs[i] == dir)
        {
            idx = i;
            break;
        }
    }
    if (idx == -1)
        return;

    uint32_t *oldDir = memGetCurrentPageDir();
    if (oldDir != dir)
        memChangePageDir(dir);

    for (int i = 0; i < 768; i++)
    {
        uint32_t pde = dir[i];
        if (pde & PAGE_FLAG_PRESENT)
        {
            uint32_t *pt = (uint32_t *)REC_PAGETABLE(i);
            for (int j = 0; j < 1024; j++)
            {
                if (pt[j] & PAGE_FLAG_PRESENT)
                {
                    pmmFreePageFrame(pt[j] & ~0xFFF);
                }
            }
            pmmFreePageFrame(pde & ~0xFFF);
        }
    }

    pageDirUsed[idx] = 0;
    if (oldDir != dir)
        memChangePageDir(oldDir);
}

int memIsMapped(uint32_t virtualAddr)
{
    uint32_t pdIndex = virtualAddr >> 22;
    uint32_t ptIndex = (virtualAddr >> 12) & 0x3FF;

    uint32_t *pageDir = REC_PAGEDIR;
    if (!(pageDir[pdIndex] & PAGE_FLAG_PRESENT))
        return 0;

    uint32_t *pt = REC_PAGETABLE(pdIndex);
    return (pt[ptIndex] & PAGE_FLAG_PRESENT);
}

void memSetupCleanPaging(void)
{
    memset(kernel_pagedir, 0, sizeof(kernel_pagedir));

    uint32_t pt0_phys = ((uint32_t)kernel_pagetables[0]) - KERNEL_START;
    kernel_pagedir[0] = pt0_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;

    for (uint32_t i = 0; i < 1024; i++)
    {
        kernel_pagetables[0][i] = (i * 0x1000) | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;
    }

    for (uint32_t t = 1; t < 4; t++)
    {
        uint32_t pdIndex = 767 + t;
        uint32_t pt_phys = ((uint32_t)kernel_pagetables[t]) - KERNEL_START;
        uint32_t phys_offset = (t - 1) * 0x400000;
        kernel_pagedir[pdIndex] = pt_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE | PAGE_FLAG_OWNER;
        for (uint32_t i = 0; i < 1024; i++)
        {
            kernel_pagetables[t][i] = (phys_offset + i * 0x1000) | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;
        }
    }

    uint32_t kpd_phys = ((uint32_t)kernel_pagedir) - KERNEL_START;
    kernel_pagedir[1023] = kpd_phys | PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE;

    memChangePageDir(kernel_pagedir);

    uint32_t cr4;
    asm volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 &= ~0x10;
    asm volatile("mov %0, %%cr4" ::"r"(cr4));

    kernel_pagedir[0] = 0;
    invalidate(0);
}

void initMemory(uint32_t memHigh, uint32_t physicalAllocStart)
{
    mem_num_vpages = 0;
    pmm_init(physicalAllocStart, memHigh);
    memset(pageDirs, 0, sizeof(pageDirs));
    memset(pageDirUsed, 0, sizeof(pageDirUsed));
    memSetupCleanPaging();
}

void invalidate(uint32_t vaddr)
{
    asm volatile("invlpg %0" ::"m"(*(char *)vaddr));
}

uint32_t pmmGetFreeFrames()
{
    return pageFrameMax - totalAlloc;
}

uint32_t pmmGetTotalFrames()
{
    return pageFrameMax;
}
