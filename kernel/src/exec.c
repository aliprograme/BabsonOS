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

static uint32_t load_elf(const char *filename, ElfInfo *info, uint32_t base_addr) {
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

    info->entry = ehdr->entry + base_addr;
    info->phnum = ehdr->phnum;
    info->phentsize = ehdr->phentsize;
    info->base_addr = base_addr;
    info->has_interp = 0;

    Elf32_Phdr *phdr = (Elf32_Phdr *)(elf + ehdr->phoff);
    
    // First pass: detect interpreter
    for (int i = 0; i < ehdr->phnum; i++) {
        if (phdr[i].type == PT_INTERP && phdr[i].filesz > 0) {
            info->has_interp = 1;
            uint32_t len = phdr[i].filesz;
            if (len > 255) len = 255;
            memcpy(info->interp, elf + phdr[i].offset, len);
            info->interp[len] = '\0';
        }
        if (phdr[i].type == PT_PHDR) {
            info->phdr_addr = phdr[i].vaddr + base_addr;
        }
    }

    // Second pass: load segments
    for (int i = 0; i < ehdr->phnum; i++) {
        if (phdr[i].type != PT_LOAD) continue;
        uint32_t vaddr = align_down(phdr[i].vaddr + base_addr);
        uint32_t mem_end = align_up(phdr[i].vaddr + base_addr + phdr[i].memsz);
        
        for (uint32_t addr = vaddr; addr < mem_end; addr += PAGE_SIZE) {
            if (!memIsMapped(addr)) {
                uint32_t phys = pmmAllocPageFrame();
                memMapPage(addr, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
            }
        }
        memcpy((void*)(phdr[i].vaddr + base_addr), elf + phdr[i].offset, phdr[i].filesz);
        if (phdr[i].memsz > phdr[i].filesz) {
            memset((void*)(phdr[i].vaddr + base_addr + phdr[i].filesz), 0, phdr[i].memsz - phdr[i].filesz);
        }
    }

    // If PT_PHDR wasn't explicitly found, it's usually at ehdr->phoff in the first PT_LOAD
    if (info->phdr_addr == 0) {
        info->phdr_addr = ehdr->phoff + base_addr; // This is a simplification
    }

    kfree(elf);
    return 1;
}

int exec_current_task(const char *cmdline, struct InterruptRegisters *regs) {
    asm volatile("cli");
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

    if (argc == 0) { asm volatile("sti"); return -1; }

    uint32_t *old_pd = (uint32_t*)currentTask->pageDirectory;
    uint32_t *new_pd = memCreatePageDir();
    if (!new_pd) { asm volatile("sti"); return -1; }

    memChangePageDir(new_pd);
    ElfInfo main_info;
    if (!load_elf(argv[0], &main_info, 0)) {
        memChangePageDir(old_pd);
        memFreePageDir(new_pd);
        asm volatile("sti");
        return -1;
    }

    ElfInfo interp_info;
    uint32_t entry_point = main_info.entry;
    uint32_t interpreter_base = 0;

    if (main_info.has_interp) {
        printf("[EXEC]: Program has interpreter: %s\n", main_info.interp);
        char interp_path[256];
        // PT_INTERP path might be relative to /tarfs or absolute. 
        // BabsonOS initrd is usually at /tarfs.
        if (main_info.interp[0] != '/') {
            strcpy(interp_path, "/tarfs/");
            strcat(interp_path, main_info.interp);
        } else {
            strcpy(interp_path, main_info.interp);
        }

        // Load interpreter at its linked address
        interpreter_base = 0; 
        if (!load_elf(interp_path, &interp_info, interpreter_base)) {
            printf("[EXEC]: Failed to load interpreter %s\n", interp_path);
            memChangePageDir(old_pd);
            memFreePageDir(new_pd);
            asm volatile("sti");
            return -1;
        }
        entry_point = interp_info.entry;
    }
    
    int num_stack_pages = 16; // 64KB stack
    uint32_t stack_virt_base = 0xC0000000 - (num_stack_pages * PAGE_SIZE);
    for (int i = 0; i < num_stack_pages; i++) {
        uint32_t phys = pmmAllocPageFrame();
        memMapPage(stack_virt_base + (i * PAGE_SIZE), phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
    }
    uint32_t stack_top = 0xC0000000; 

    uint32_t *ustack = (uint32_t *)stack_top;
    char *stack_str_ptr = (char *)stack_virt_base + 0x1000; // Move strings further up
    uint32_t arg_addrs[16];
    for (int i = 0; i < argc; i++) {
        strcpy(stack_str_ptr, argv[i]);
        arg_addrs[i] = (uint32_t)stack_str_ptr;
        stack_str_ptr += strlen(argv[i]) + 1;
    }

    // --- PUSH AUXILIARY VECTOR (Reverse order so it's read correctly) ---
    // The RTLD expects to find AT_PHDR, etc. and end at AT_NULL as it moves UP the stack.
    *(--ustack) = 0;             *(--ustack) = AT_NULL;
    *(--ustack) = interpreter_base; *(--ustack) = AT_BASE;
    *(--ustack) = PAGE_SIZE;     *(--ustack) = AT_PAGESZ;
    *(--ustack) = main_info.phdr_addr; *(--ustack) = AT_PHDR;
    *(--ustack) = main_info.phentsize; *(--ustack) = AT_PHENT;
    *(--ustack) = main_info.phnum; *(--ustack) = AT_PHNUM;
    *(--ustack) = main_info.entry; *(--ustack) = AT_ENTRY;

    // --- PUSH ENV (empty for now) ---
    *(--ustack) = 0; 

    // --- PUSH ARGV ---
    *(--ustack) = 0;
    for (int i = argc - 1; i >= 0; i--) {
        *(--ustack) = arg_addrs[i];
    }
    
    // --- PUSH ARGC ---
    *(--ustack) = (uint32_t)argc;
    
    uint32_t final_esp = (uint32_t)ustack;

    currentTask->pageDirectory = (uint32_t)new_pd;
    currentTask->heap_end = 0x40000000;

    regs->eip = entry_point;
    regs->useresp = final_esp;
    regs->cs = 0x1B;
    regs->ds = 0x23;
    regs->es = 0x23;
    regs->fs = 0x23;
    regs->gs = 0x23;
    regs->ss = 0x23;
    regs->eax = 0;

    memFreePageDir(old_pd);
    asm volatile("sti");
    return 0;
}

int run_program(const char *filename) {
    // Disable interrupts to prevent scheduler from switching CR3 while we load ELF
    asm volatile("cli");

    uint32_t *pd = memCreatePageDir();
    if (!pd) {
        asm volatile("sti");
        return 0;
    }
    
    uint32_t *old_pd = memGetCurrentPageDir();
    memChangePageDir(pd);
    
    ElfInfo main_info;
    if (!load_elf(filename, &main_info, 0)) {
        memChangePageDir(old_pd);
        memFreePageDir(pd);
        asm volatile("sti");
        return 0;
    }

    ElfInfo interp_info;
    uint32_t entry_point = main_info.entry;
    uint32_t interpreter_base = 0;

    if (main_info.has_interp) {
        printf("[EXEC]: Program has interpreter: %s\n", main_info.interp);
        char interp_path[256];
        if (main_info.interp[0] != '/') {
            strcpy(interp_path, "/tarfs/");
            strcat(interp_path, main_info.interp);
        } else {
            strcpy(interp_path, main_info.interp);
        }

        interpreter_base = 0; 
        if (!load_elf(interp_path, &interp_info, interpreter_base)) {
            printf("[EXEC]: Failed to load interpreter %s\n", interp_path);
            memChangePageDir(old_pd);
            memFreePageDir(pd);
            asm volatile("sti");
            return 0;
        }
        entry_point = interp_info.entry;
    }
    
    int num_stack_pages = 16; // 64KB
    uint32_t stack_virt_base = 0xC0000000 - (num_stack_pages * PAGE_SIZE);
    for (int i = 0; i < num_stack_pages; i++) {
        uint32_t phys = pmmAllocPageFrame();
        memMapPage(stack_virt_base + (i * PAGE_SIZE), phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
    }
    
    uint32_t *ustack = (uint32_t *)0xC0000000;

    // --- PUSH AUXILIARY VECTOR (Reverse order so it's read correctly) ---
    *(--ustack) = 0;             *(--ustack) = AT_NULL;
    *(--ustack) = interpreter_base; *(--ustack) = AT_BASE;
    *(--ustack) = PAGE_SIZE;     *(--ustack) = AT_PAGESZ;
    *(--ustack) = main_info.phdr_addr; *(--ustack) = AT_PHDR;
    *(--ustack) = main_info.phentsize; *(--ustack) = AT_PHENT;
    *(--ustack) = main_info.phnum; *(--ustack) = AT_PHNUM;
    *(--ustack) = main_info.entry; *(--ustack) = AT_ENTRY;

    // --- PUSH ENV (empty) ---
    *(--ustack) = 0;

    // --- PUSH ARGV (empty) ---
    *(--ustack) = 0; 
    
    // --- PUSH ARGC (0) ---
    *(--ustack) = 0; 
    
    uint32_t final_user_esp = (uint32_t)ustack;

    memChangePageDir(old_pd);
    
    Task *t = createUserTaskWithPageDir((void(*)(void))entry_point, pd, final_user_esp);
    
    asm volatile("sti");
    return t ? t->id : 0;
}
