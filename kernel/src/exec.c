#include "exec.h"
#include "vfs.h"
#include "memory.h"
#include "task.h"
#include "kmalloc.h"
#include "stdio.h"
#include "util.h"

#define PAGE_SIZE 4096
#define PT_LOAD 1
#define PT_INTERP 3
#define PT_PHDR 4

static inline uint32_t align_down(uint32_t addr) { return addr & ~(PAGE_SIZE - 1); }
static inline uint32_t align_up(uint32_t addr)   { return (addr + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1); }

/* Unconditionally ensures the page is mapped with correct User/Supervisor bits */
static void force_map_and_zero_user_page(uint32_t addr)
{
    // Do NOT rely on memIsMapped here. Force the mapping to guarantee 
    // that the page table entries explicitly contain PAGE_FLAG_USER.
    uint32_t phys = pmmAllocPageFrame();
    
    // Explicitly link the physical frame with User + Writable privileges
    memMapPage(addr, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
    
    // Clear out the memory frame completely
    memset((void*)addr, 0, PAGE_SIZE);
}

/* Reads the absolute file into a safe tracking buffer while maintaining PD safety boundaries */
static uint8_t *read_file_to_kernel_buffer(const char *filename, uint32_t *out_size)
{
    int fd = vfs_open(filename, 0);
    if (fd < 0) return NULL;

    File *f = currentTask->fd_table[fd];
    uint32_t size = f->node->length;
    
    uint8_t *buf = (uint8_t *)kmalloc(size);
    if (!buf) 
    { 
        vfs_close(fd); 
        return NULL; 
    }
    
    vfs_read(fd, buf, size);
    vfs_close(fd);
    
    *out_size = size;
    return buf;
}

static uint32_t parse_and_map_elf(uint8_t *elf_buf, ElfInfo *info, uint32_t base_addr)
{
    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)elf_buf;
    if (!(elf_buf[0] == 0x7F && elf_buf[1] == 'E' && elf_buf[2] == 'L' && elf_buf[3] == 'F'))
    {
        return 0;
    }

    info->entry      = ehdr->entry + base_addr;
    info->phnum      = ehdr->phnum;
    info->phentsize  = ehdr->phentsize;
    info->base_addr  = base_addr;
    info->has_interp = 0;
    info->phdr_addr  = 0;

    Elf32_Phdr *phdr = (Elf32_Phdr *)(elf_buf + ehdr->phoff);

    for (int i = 0; i < ehdr->phnum; i++)
    {
        if (phdr[i].type == PT_INTERP && phdr[i].filesz > 0)
        {
            info->has_interp = 1;
            uint32_t len = phdr[i].filesz;
            if (len > 255) len = 255;
            memcpy(info->interp, elf_buf + phdr[i].offset, len);
            info->interp[len] = '\0';
        }
        if (phdr[i].type == PT_PHDR)
        {
            info->phdr_addr = phdr[i].vaddr + base_addr;
        }
    }

    // Allocate physical space loop
    for (int i = 0; i < ehdr->phnum; i++)
    {
        if (phdr[i].type != PT_LOAD) continue;

        uint32_t vaddr   = align_down(phdr[i].vaddr + base_addr);
        uint32_t mem_end = align_up(phdr[i].vaddr + base_addr + phdr[i].memsz);

        for (uint32_t addr = vaddr; addr < mem_end; addr += PAGE_SIZE)
        {
            force_map_and_zero_user_page(addr);
        }

        // Copy raw ELF segment bytes into the mapped space
        memcpy((void *)(phdr[i].vaddr + base_addr), elf_buf + phdr[i].offset, phdr[i].filesz);

        // Zero out the remaining BSS spacing bounds
        if (phdr[i].memsz > phdr[i].filesz)
        {
            memset((void *)(phdr[i].vaddr + base_addr + phdr[i].filesz), 0, phdr[i].memsz - phdr[i].filesz);
        }
    }

    if (info->phdr_addr == 0)
    {
        for (int i = 0; i < ehdr->phnum; i++)
        {
            if (phdr[i].type == PT_LOAD && phdr[i].offset == 0)
            {
                info->phdr_addr = phdr[i].vaddr + base_addr + ehdr->phoff;
                break;
            }
        }
    }

    // CRITICAL: Flush the hardware TLB cache completely right after mutating the mappings
    asm volatile(
        "mov %%cr3, %%eax\n\t"
        "mov %%eax, %%cr3\n\t"
        ::: "eax", "memory"
    );

    return 1;
}

#define PUSH_AUXV(sp, type, val) \
    do { *(--sp) = (uint32_t)(val); *(--sp) = (uint32_t)(type); } while (0)

int exec_current_task(const char *cmdline, struct InterruptRegisters *regs)
{
    asm volatile("cli");

    char buf[256];
    strcpy(buf, cmdline);
    char *argv[16];
    int argc = 0;
    char *token = buf;
    while (*token && argc < 16)
    {
        while (*token == ' ') *token++ = '\0';
        if (*token == '\0') break;
        argv[argc++] = token;
        while (*token && *token != ' ') token++;
    }

    if (argc == 0) { asm volatile("sti"); return -1; }

    // Read files safely into kernel pointers BEFORE transforming page tables
    uint32_t main_size = 0;
    uint8_t *main_elf_buf = read_file_to_kernel_buffer(argv[0], &main_size);
    if (!main_elf_buf)
    {
        asm volatile("sti");
        return -1;
    }

    Elf32_Ehdr *tmp_ehdr = (Elf32_Ehdr *)main_elf_buf;
    Elf32_Phdr *tmp_phdr = (Elf32_Phdr *)(main_elf_buf + tmp_ehdr->phoff);
    char interp_path[256];
    int has_interp = 0;

    for (int i = 0; i < tmp_ehdr->phnum; i++)
    {
        if (tmp_phdr[i].type == PT_INTERP && tmp_phdr[i].filesz > 0)
        {
            has_interp = 1;
            uint32_t len = tmp_phdr[i].filesz;
            if (len > 255) len = 255;
            memcpy(interp_path, main_elf_buf + tmp_phdr[i].offset, len);
            interp_path[len] = '\0';
            break;
        }
    }

    uint8_t *interp_elf_buf = NULL;
    uint32_t interp_size = 0;
    if (has_interp)
    {
        char resolved_interp_path[256];
        if (interp_path[0] != '/')
        {
            strcpy(resolved_interp_path, "/tarfs/");
            strcat(resolved_interp_path, interp_path);
        }
        else
        {
            strcpy(resolved_interp_path, interp_path);
        }
        
        interp_elf_buf = read_file_to_kernel_buffer(resolved_interp_path, &interp_size);
        if (!interp_elf_buf)
        {
            kfree(main_elf_buf);
            asm volatile("sti");
            return -1;
        }
    }

    // Allocate isolated target space directories
    uint32_t *old_pd = (uint32_t *)currentTask->pageDirectory;
    uint32_t *new_pd = memCreatePageDir();
    if (!new_pd) 
    { 
        kfree(main_elf_buf);
        if (interp_elf_buf) kfree(interp_elf_buf);
        asm volatile("sti"); 
        return -1; 
    }

    // Mutate memory directory state mapping frames safely
    memChangePageDir(new_pd);

    ElfInfo main_info;
    if (!parse_and_map_elf(main_elf_buf, &main_info, 0))
    {
        memChangePageDir(old_pd);
        memFreePageDir(new_pd);
        kfree(main_elf_buf);
        if (interp_elf_buf) kfree(interp_elf_buf);
        asm volatile("sti");
        return -1;
    }

    ElfInfo interp_info;
    uint32_t entry_point      = main_info.entry;
    uint32_t interpreter_base = 0;

    if (has_interp && interp_elf_buf)
    {
        interpreter_base = 0x10000000; 
        if (!parse_and_map_elf(interp_elf_buf, &interp_info, 0))
        {
            memChangePageDir(old_pd);
            memFreePageDir(new_pd);
            kfree(main_elf_buf);
            kfree(interp_elf_buf);
            asm volatile("sti");
            return -1;
        }
        entry_point = interp_info.entry;
    }

    // Clean up temporary files
    kfree(main_elf_buf);
    if (interp_elf_buf) kfree(interp_elf_buf);

    // Setup isolated stack page boundaries
    int num_stack_pages      = 16;
    uint32_t stack_virt_base = 0xC0000000 - (num_stack_pages * PAGE_SIZE);
    for (int i = 0; i < num_stack_pages; i++)
    {
        force_map_and_zero_user_page(stack_virt_base + (i * PAGE_SIZE));
    }

    char *stack_str_ptr = (char *)stack_virt_base + 0x2000;
    uint32_t arg_addrs[16];
    for (int i = 0; i < argc; i++)
    {
        strcpy(stack_str_ptr, argv[i]);
        arg_addrs[i]   = (uint32_t)stack_str_ptr;
        stack_str_ptr += strlen(argv[i]) + 1;
    }

    uint32_t *ustack = (uint32_t *)0xC0000000;

    PUSH_AUXV(ustack, AT_NULL,   0);
    PUSH_AUXV(ustack, AT_BASE,   interpreter_base);
    PUSH_AUXV(ustack, AT_PAGESZ, PAGE_SIZE);
    PUSH_AUXV(ustack, AT_PHDR,   main_info.phdr_addr);
    PUSH_AUXV(ustack, AT_PHENT,  main_info.phentsize);
    PUSH_AUXV(ustack, AT_PHNUM,  main_info.phnum);
    PUSH_AUXV(ustack, AT_ENTRY,  main_info.entry);

    *(--ustack) = 0; 
    *(--ustack) = 0; 
    
    for (int i = argc - 1; i >= 0; i--)
        *(--ustack) = arg_addrs[i];

    *(--ustack) = (uint32_t)argc;

    uint32_t final_esp = (uint32_t)ustack;

    currentTask->pageDirectory = (uint32_t)new_pd;
    currentTask->heap_end      = 0x50000000;

    regs->eip     = entry_point;
    regs->useresp = final_esp;
    regs->cs      = 0x1B;
    regs->ds      = 0x23;
    regs->es      = 0x23;
    regs->fs      = 0x23;
    regs->gs      = 0x23;
    regs->ss      = 0x23;
    regs->eax     = 0;

    memFreePageDir(old_pd);
    asm volatile("sti");
    return 0;
}

int run_program(const char *filename)
{
    asm volatile("cli");

    uint32_t main_size = 0;
    uint8_t *main_elf_buf = read_file_to_kernel_buffer(filename, &main_size);
    if (!main_elf_buf)
    {
        asm volatile("sti");
        return 0;
    }

    Elf32_Ehdr *tmp_ehdr = (Elf32_Ehdr *)main_elf_buf;
    Elf32_Phdr *tmp_phdr = (Elf32_Phdr *)(main_elf_buf + tmp_ehdr->phoff);
    int has_interp = 0;

    for (int i = 0; i < tmp_ehdr->phnum; i++)
    {
        if (tmp_phdr[i].type == PT_INTERP && tmp_phdr[i].filesz > 0)
        {
            has_interp = 1;
            break;
        }
    }

    uint8_t *interp_elf_buf = NULL;
    uint32_t interp_size = 0;
    if (has_interp)
    {
        interp_elf_buf = read_file_to_kernel_buffer("/tarfs/ld-babson.so", &interp_size);
        if (!interp_elf_buf)
        {
            kfree(main_elf_buf);
            asm volatile("sti");
            return 0;
        }
    }

    uint32_t *pd = memCreatePageDir();
    if (!pd) 
    { 
        kfree(main_elf_buf);
        if (interp_elf_buf) kfree(interp_elf_buf);
        asm volatile("sti"); 
        return 0; 
    }

    uint32_t *old_pd = memGetCurrentPageDir();
    memChangePageDir(pd);

    ElfInfo main_info;
    if (!parse_and_map_elf(main_elf_buf, &main_info, 0))
    {
        memChangePageDir(old_pd);
        memFreePageDir(pd);
        kfree(main_elf_buf);
        if (interp_elf_buf) kfree(interp_elf_buf);
        asm volatile("sti");
        return 0;
    }

    uint32_t entry_point = main_info.entry;
    if (has_interp && interp_elf_buf)
    {
        ElfInfo interp_info;
        if (!parse_and_map_elf(interp_elf_buf, &interp_info, 0))
        {
            memChangePageDir(old_pd);
            memFreePageDir(pd);
            kfree(main_elf_buf);
            kfree(interp_elf_buf);
            asm volatile("sti");
            return 0;
        }
        entry_point = interp_info.entry;
    }

    kfree(main_elf_buf);
    if (interp_elf_buf) kfree(interp_elf_buf);

    int num_stack_pages = 16;
    uint32_t stack_virt_base = 0xC0000000 - (num_stack_pages * PAGE_SIZE);
    for (int i = 0; i < num_stack_pages; i++)
    {
        force_map_and_zero_user_page(stack_virt_base + (i * PAGE_SIZE));
    }

    uint32_t *ustack = (uint32_t *)0xC0000000;
    PUSH_AUXV(ustack, AT_NULL,   0);
    PUSH_AUXV(ustack, AT_BASE,   0x10000000);
    PUSH_AUXV(ustack, AT_PAGESZ, PAGE_SIZE);
    PUSH_AUXV(ustack, AT_PHDR,   main_info.phdr_addr);
    PUSH_AUXV(ustack, AT_PHENT,  main_info.phentsize);
    PUSH_AUXV(ustack, AT_PHNUM,  main_info.phnum);
    PUSH_AUXV(ustack, AT_ENTRY,  main_info.entry);

    *(--ustack) = 0;
    *(--ustack) = 0;
    *(--ustack) = 0;

    uint32_t final_user_esp = (uint32_t)ustack;
    memChangePageDir(old_pd);

    Task *t = createUserTaskWithPageDir((void (*)(void))entry_point, pd, final_user_esp);

    asm volatile("sti");
    return t ? t->id : 0;
}