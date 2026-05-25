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

// Internal ELF loader: Loads into current address space
static uint32_t load_elf(const char *filename, uint32_t *entry_out) {
    int fd = vfs_open(filename, 0);
    if (fd < 0) return 0;

    File *f = currentTask->fd_table[fd];
    uint32_t size = f->node->length;
    uint8_t *elf = (uint8_t *)kmalloc(size);
    vfs_read(fd, elf, size);
    vfs_close(fd);

    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)elf;
    if (!(elf[0] == 0x7F && elf[1] == 'E' && elf[2] == 'L' && elf[3] == 'F')) {
        kfree(elf); return 0;
    }

    Elf32_Phdr *phdr = (Elf32_Phdr *)(elf + ehdr->phoff);
    for (int i = 0; i < ehdr->phnum; i++) {
        if (phdr[i].type != PT_LOAD) continue;
        uint32_t vaddr = align_down(phdr[i].vaddr);
        uint32_t mem_end = align_up(phdr[i].vaddr + phdr[i].memsz);
        for (uint32_t addr = vaddr; addr < mem_end; addr += PAGE_SIZE) {
            uint32_t phys = pmmAllocPageFrame();
            memMapPage(addr, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
        }
        memcpy((void*)phdr[i].vaddr, elf + phdr[i].offset, phdr[i].filesz);
        memset((void*)(phdr[i].vaddr + phdr[i].filesz), 0, phdr[i].memsz - phdr[i].filesz);
    }

    *entry_out = ehdr->entry;
    kfree(elf);
    return 1;
}

int exec_current_task(const char *cmdline, struct InterruptRegisters *regs) {
    // 1. Parse Args
    char buf[256];
    strcpy(buf, cmdline);
    char *argv[16]; int argc = 0;
    char *token = buf;
    while (*token && argc < 16) {
        while (*token == ' ') *token++ = '\0';
        if (*token == '\0') break;
        argv[argc++] = token;
        while (*token && *token != ' ') token++;
    }

    // for (int i = 0; i < argc; i++) {
    //     printf("DEBUG: args%d = %s \n",i,argv[i]);
    // }
    
    if (argc == 0) return -1;

    // 2. Create NEW address space for the image
    uint32_t *old_pd = (uint32_t*)currentTask->pageDirectory;
    uint32_t *new_pd = memCreatePageDir();
    if (!new_pd) return -1;

    // 3. Switch to new PD to load ELF
    memChangePageDir(new_pd);
    uint32_t entry;
    if (!load_elf(argv[0], &entry)) {
        memChangePageDir(old_pd);
        memFreePageDir(new_pd);
        return -1;
    }

    // 4. Setup Stack & Args in new space
    uint32_t stack_phys = pmmAllocPageFrame();
    uint32_t stack_virt_base = 0xBFFFE000;
    uint32_t stack_top = stack_virt_base + PAGE_SIZE;
    memMapPage(stack_virt_base, stack_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);

    uint32_t *ustack = (uint32_t *)stack_top;
    uint32_t arg_addrs[16];
    char *stack_str_ptr = (char *)stack_virt_base + (PAGE_SIZE / 2);
    for (int i = 0; i < argc; i++) {
        strcpy(stack_str_ptr, argv[i]);
        printf("DEBUG: args%d = %s \n",i,argv[i]);
        arg_addrs[i] = (uint32_t)stack_str_ptr;
        stack_str_ptr += strlen(argv[i]) + 1;
    }
    ustack -= (argc + 1);
    for (int i = 0; i < argc; i++) ustack[i] = arg_addrs[i];
    ustack[argc] = 0;
    uint32_t argv_ptr = (uint32_t)ustack;
    *(--ustack) = argv_ptr;
    *(--ustack) = argc;
    uint32_t final_esp = (uint32_t)ustack;

    // 5. Commit changes to Task
    currentTask->pageDirectory = (uint32_t)new_pd;
    currentTask->heap_end = 0x40000000;
    
    // 6. Update interrupt registers for return to userland
    regs->eip = entry;
    regs->useresp = final_esp;
    regs->eax = 0; // Child sees 0

    // 7. Cleanup OLD address space
    // CRITICAL: We are now running on new PD, so we can free old PD safely
    memFreePageDir(old_pd);

    return 0; // Success
}

// Old run_program now used for init spawning
int run_program(const char *filename) {
    uint32_t *pd = memCreatePageDir();
    if (!pd) return 0;
    
    uint32_t *old_pd = memGetCurrentPageDir();
    memChangePageDir(pd);
    
    uint32_t entry;
    if (!load_elf(filename, &entry)) {
        memChangePageDir(old_pd);
        memFreePageDir(pd);
        return 0;
    }
    
    uint32_t stack_phys = pmmAllocPageFrame();
    uint32_t stack_virt = 0xBFFFE000;
    memMapPage(stack_virt, stack_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
    
    memChangePageDir(old_pd);
    
    Task *t = createUserTaskWithPageDir((void(*)(void))entry, pd, stack_virt + 4096);
    return t ? t->id : 0;
}
