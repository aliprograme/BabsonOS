#include "exec.h"
#include "vfs.h"
#include "memory.h"
#include "task.h"
#include "kmalloc.h"
#include "stdio.h"
#include "util.h"

#define PAGE_SIZE 4096
#define PT_LOAD 1

// Align helper
static inline uint32_t align_down(uint32_t addr) {
    return addr & ~(PAGE_SIZE - 1);
}

static inline uint32_t align_up(uint32_t addr) {
    return (addr + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
}

int run_program(const char *filename)
{
    // ---------------------------
    // 1. OPEN FILE
    // ---------------------------
    int fd = vfs_open(filename, 0);
    if (fd < 0) {
        printf("[ELF]: File not found: %s\n", filename);
        return 0;
    }

    File *f = currentTask->fd_table[fd];
    uint32_t size = f->node->length;

    uint8_t *elf = (uint8_t *)kmalloc(size);
    if (!elf) {
        printf("[ELF]: Out of memory\n");
        vfs_close(fd);
        return 0;
    }

    vfs_read(fd, elf, size);

    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)elf;

    // ---------------------------
    // 2. VALIDATE ELF
    // ---------------------------
    if (!(elf[0] == 0x7F &&
          elf[1] == 'E' &&
          elf[2] == 'L' &&
          elf[3] == 'F')) {
        printf("[ELF]: Not a valid ELF file\n");
        kfree(elf);
        vfs_close(fd);
        return 0;
    }

    if (ehdr->bits != 1) {
        printf("[ELF]: Not 32-bit ELF\n");
        kfree(elf);
        vfs_close(fd);
        return 0;
    }

    // ---------------------------
    // 3. CREATE NEW ADDRESS SPACE
    // ---------------------------
    uint32_t *old_pd = memGetCurrentPageDir();
    uint32_t *pd = memCreatePageDir();

    if (!pd) {
        printf("[ELF]: Failed to create page directory\n");
        kfree(elf);
        vfs_close(fd);
        return 0;
    }

    memChangePageDir(pd);

    // ---------------------------
    // 4. LOAD PROGRAM HEADERS
    // ---------------------------
    Elf32_Phdr *phdr = (Elf32_Phdr *)(elf + ehdr->phoff);

    for (int i = 0; i < ehdr->phnum; i++)
    {
        if (phdr[i].type != PT_LOAD)
            continue;

        uint32_t vaddr = align_down(phdr[i].vaddr);
        uint32_t mem_end = align_up(phdr[i].vaddr + phdr[i].memsz);

        // map pages
        for (uint32_t addr = vaddr; addr < mem_end; addr += PAGE_SIZE)
        {
            uint32_t phys = pmmAllocPageFrame();
            memMapPage(addr, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
        }

        // copy segment
        for (uint32_t j = 0; j < phdr[i].filesz; j++)
        {
            ((uint8_t *)phdr[i].vaddr)[j] =
                elf[phdr[i].offset + j];
        }

        // zero BSS
        for (uint32_t j = phdr[i].filesz; j < phdr[i].memsz; j++)
        {
            ((uint8_t *)phdr[i].vaddr)[j] = 0;
        }
    }

    // ---------------------------
    // 5. USER STACK
    // ---------------------------
    uint32_t stack_phys = pmmAllocPageFrame();
    uint32_t stack_virt = 0xBFFFE000;

    memMapPage(stack_virt, stack_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);

    // restore kernel page dir BEFORE task creation
    memChangePageDir(old_pd);

    // ---------------------------
    // 6. ENTRY POINT FIX (IMPORTANT)
    // ---------------------------
    uint32_t entry = ehdr->entry;

    if (entry == 0) {
        printf("[ELF]: Invalid entry point (0x0)\n");
        kfree(elf);
        vfs_close(fd);
        return 0;
    }

    // ---------------------------
    // 7. CREATE TASK
    // ---------------------------
    Task *t = createUserTaskWithPageDir(
        (void (*)(void))entry,
        pd,
        stack_virt + PAGE_SIZE
    );

    printf("[ELF]: Loaded %s entry=0x%x\n", filename, entry);

    kfree(elf);
    vfs_close(fd);

    return t ? t->id : 0;
}