#include "exec.h"
#include "vfs.h"
#include "memory.h"
#include "task.h"
#include "kmalloc.h"
#include "stdio.h"
#include "util.h"

#define PAGE_SIZE 4096
#define PT_LOAD 1

static inline uint32_t align_down(uint32_t addr) {
    return addr & ~(PAGE_SIZE - 1);
}

static inline uint32_t align_up(uint32_t addr) {
    return (addr + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
}

static uint32_t load_elf(const char *filename, uint32_t *entry_out) {
    printf("ELF %s: Loading ELF executable...\n", filename);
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
        printf("DEBUG: Mapping segment %d at vaddr 0x%x (size 0x%x)\n", i, phdr[i].vaddr, phdr[i].memsz);
        for (uint32_t addr = vaddr; addr < mem_end; addr += PAGE_SIZE) {
            uint32_t phys = pmmAllocPageFrame();
            printf("DEBUG: Mapping vaddr 0x%x to paddr 0x%x\n", addr, phys);
            memMapPage(addr, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
        }
        printf("DEBUG: Copying filesz 0x%x to vaddr 0x%x\n", phdr[i].filesz, phdr[i].vaddr);
        memcpy((void*)phdr[i].vaddr, elf + phdr[i].offset, phdr[i].filesz);
        printf("DEBUG: Zeroing memsz-filesz 0x%x at vaddr 0x%x\n", phdr[i].memsz - phdr[i].filesz, phdr[i].vaddr + phdr[i].filesz);
        memset((void*)(phdr[i].vaddr + phdr[i].filesz), 0, phdr[i].memsz - phdr[i].filesz);
    }

    *entry_out = ehdr->entry;
    kfree(elf);
    return 1;
}

int exec_current_task(const char *cmdline, struct InterruptRegisters *regs) {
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

    if (argc == 0) return -1;

    uint32_t *old_pd = (uint32_t*)currentTask->pageDirectory;
    uint32_t *new_pd = memCreatePageDir();
    if (!new_pd) return -1;

    memChangePageDir(new_pd);
    uint32_t entry;
    if (!load_elf(argv[0], &entry)) {
        memChangePageDir(old_pd);
        memFreePageDir(new_pd);
        return -1;
    }
    
    uint32_t stack_phys = pmmAllocPageFrame();
    uint32_t stack_virt_base = 0xBFFF0000;
    uint32_t stack_top = stack_virt_base + PAGE_SIZE; 
    memMapPage(stack_virt_base, stack_phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);

    uint32_t *ustack = (uint32_t *)stack_top;
    char *stack_str_ptr = (char *)stack_virt_base + 0x400; 
    uint32_t arg_addrs[16];
    for (int i = 0; i < argc; i++) {
        strcpy(stack_str_ptr, argv[i]);
        arg_addrs[i] = (uint32_t)stack_str_ptr;
        stack_str_ptr += strlen(argv[i]) + 1;
    }

    ustack -= (argc + 1);
    for (int i = 0; i < argc; i++) ustack[i] = arg_addrs[i];
    ustack[argc] = 0;
    
    uint32_t argv_ptr = (uint32_t)ustack;
    *(--ustack) = argv_ptr;
    *(--ustack) = (uint32_t)argc;
    
    uint32_t final_esp = (uint32_t)ustack;

    currentTask->pageDirectory = (uint32_t)new_pd;
    currentTask->heap_end = 0x40000000;

    regs->eip = entry;
    regs->useresp = final_esp;
    regs->cs = 0x1B;
    regs->ds = 0x23;
    regs->es = 0x23;
    regs->fs = 0x23;
    regs->gs = 0x23;
    regs->ss = 0x23;
    regs->eax = 0;

    memFreePageDir(old_pd);

    return 0;
}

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
    
    uint32_t *ustack = (uint32_t *)(stack_virt + 4096);
    *(--ustack) = 0; 
    *(--ustack) = 0; 
    
    uint32_t final_user_esp = (uint32_t)ustack;

    memChangePageDir(old_pd);
    
    Task *t = createUserTaskWithPageDir((void(*)(void))entry, pd, final_user_esp);
    return t ? t->id : 0;
}
