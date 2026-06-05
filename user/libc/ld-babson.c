#include "stdint.h"
#include "syscall.h"
#include "string.h"
#include "stdlib.h"

typedef struct {
    uint8_t  magic[4];
    uint8_t  bits;
    uint8_t  endian;
    uint8_t  hdr_version;
    uint8_t  osabi;
    uint8_t  pad[8];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint32_t entry;
    uint32_t phoff;
    uint32_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
} Elf32_Ehdr;

typedef struct {
    uint32_t type;
    uint32_t offset;
    uint32_t vaddr;
    uint32_t paddr;
    uint32_t filesz;
    uint32_t memsz;
    uint32_t flags;
    uint32_t align;
} Elf32_Phdr;

typedef struct {
    int32_t d_tag;
    union {
        uint32_t d_val;
        uint32_t d_ptr;
    } d_un;
} Elf32_Dyn;

typedef struct {
    uint32_t st_name;
    uint32_t st_value;
    uint32_t st_size;
    uint8_t  st_info;
    uint8_t  st_other;
    uint16_t st_shndx;
} Elf32_Sym;

typedef struct {
    uint32_t r_offset;
    uint32_t r_info;
} Elf32_Rel;

#define PT_LOAD    1
#define PT_DYNAMIC 2

#define DT_NULL     0
#define DT_NEEDED   1
#define DT_PLTRELSZ 2
#define DT_PLTGOT   3
#define DT_HASH     4
#define DT_STRTAB   5
#define DT_SYMTAB   6
#define DT_REL      17
#define DT_RELSZ    18
#define DT_JMPREL   23

#define ELF32_R_SYM(i)     ((i)>>8)
#define ELF32_R_TYPE(i)    ((uint8_t)(i))

#define R_386_32            1
#define R_386_PC32          2
#define R_386_GLOB_DAT      6
#define R_386_JUMP_SLOT     7
#define R_386_RELATIVE      8

#define AT_PHDR   3
#define AT_PHNUM  5
#define AT_ENTRY  9
#define AT_BASE   7

#define SEEK_SET  0

typedef struct {
    uint32_t a_type;
    uint32_t a_val;
} Elf32_auxv_t;

typedef struct Library {
    uint32_t base;
    Elf32_Dyn *dynamic;
    char *strtab;
    Elf32_Sym *symtab;
    uint32_t *hashtab;
    struct Library *next;
} Library_t;

Library_t *libs_head = NULL;

static void print_hex(uint32_t val) {
    char buf[16];
    sys_print(utoa(val, buf, 16));
}

static void* load_library(const char *path) {
    int fd = sys_open(path, 0);
    if (fd < 0) return 0;

    Elf32_Ehdr ehdr;
    sys_read_vfs(fd, &ehdr, sizeof(ehdr));

    Elf32_Phdr *phdrs = (Elf32_Phdr *)sys_mmap(0, ehdr.phnum * sizeof(Elf32_Phdr), 0);
    sys_lseek(fd, ehdr.phoff, SEEK_SET);
    sys_read_vfs(fd, phdrs, ehdr.phnum * sizeof(Elf32_Phdr));

    uint32_t min_vaddr = 0xFFFFFFFF;
    uint32_t max_vaddr = 0;
    for (int i = 0; i < ehdr.phnum; i++) {
        if (phdrs[i].type == PT_LOAD) {
            if (phdrs[i].vaddr < min_vaddr) min_vaddr = phdrs[i].vaddr;
            if (phdrs[i].vaddr + phdrs[i].memsz > max_vaddr) max_vaddr = phdrs[i].vaddr + phdrs[i].memsz;
        }
    }

    void *load_addr = sys_mmap(0, max_vaddr - min_vaddr, 0);
    uint32_t delta = (uint32_t)load_addr - min_vaddr;

    Library_t *lib = (Library_t *)sys_mmap(0, sizeof(Library_t), 0);
    lib->base = delta;
    lib->dynamic = 0;
    lib->strtab = 0;
    lib->symtab = 0;
    lib->hashtab = 0;
    lib->next = libs_head;
    libs_head = lib;

    for (int i = 0; i < ehdr.phnum; i++) {
        if (phdrs[i].type == PT_LOAD) {
            sys_lseek(fd, phdrs[i].offset, SEEK_SET);
            sys_read_vfs(fd, (void *)(phdrs[i].vaddr + delta), phdrs[i].filesz);
            if (phdrs[i].memsz > phdrs[i].filesz) {
                memset((void *)(phdrs[i].vaddr + delta + phdrs[i].filesz), 0, phdrs[i].memsz - phdrs[i].filesz);
            }
        } else if (phdrs[i].type == PT_DYNAMIC) {
            lib->dynamic = (Elf32_Dyn *)(phdrs[i].vaddr + delta);
        }
    }

    if (lib->dynamic) {
        for (Elf32_Dyn *d = lib->dynamic; d->d_tag != DT_NULL; d++) {
            if (d->d_tag == DT_STRTAB) lib->strtab = (char *)(d->d_un.d_ptr + delta);
            if (d->d_tag == DT_SYMTAB) lib->symtab = (Elf32_Sym *)(d->d_un.d_ptr + delta);
            if (d->d_tag == DT_HASH) lib->hashtab = (uint32_t *)(d->d_un.d_ptr + delta);
        }
    }

    sys_close(fd);
    return (void *)delta;
}

static uint32_t lookup_symbol(const char *name) {
    for (Library_t *l = libs_head; l; l = l->next) {
        if (!l->symtab || !l->strtab || !l->hashtab) continue;
        uint32_t nchains = l->hashtab[1];
        for (uint32_t i = 0; i < nchains; i++) {
            Elf32_Sym *sym = &l->symtab[i];
            if (sym->st_shndx != 0 && sym->st_name != 0) {
                if (strcmp(l->strtab + sym->st_name, name) == 0) {
                    return sym->st_value + l->base;
                }
            }
        }
    }
    return 0;
}

static void relocate(uint32_t base, Elf32_Dyn *dynamic) {
    if (!dynamic) return;
    Elf32_Rel *rel = 0;
    uint32_t relsz = 0;
    Elf32_Rel *jmprel = 0;
    uint32_t jmprelsz = 0;
    char *strtab = 0;
    Elf32_Sym *symtab = 0;

    for (Elf32_Dyn *d = dynamic; d->d_tag != DT_NULL; d++) {
        uint32_t ptr = d->d_un.d_ptr;
        if (ptr < 0x00100000) ptr += base;
        if (d->d_tag == DT_REL) rel = (Elf32_Rel *)ptr;
        if (d->d_tag == DT_RELSZ) relsz = d->d_un.d_val;
        if (d->d_tag == DT_JMPREL) jmprel = (Elf32_Rel *)ptr;
        if (d->d_tag == DT_PLTRELSZ) jmprelsz = d->d_un.d_val;
        if (d->d_tag == DT_STRTAB) strtab = (char *)ptr;
        if (d->d_tag == DT_SYMTAB) symtab = (Elf32_Sym *)ptr;
    }

    if (rel) {
        for (uint32_t i = 0; i < relsz / sizeof(Elf32_Rel); i++) {
            uint32_t *ptr = (uint32_t *)(rel[i].r_offset + base);
            int type = ELF32_R_TYPE(rel[i].r_info);
            int symidx = ELF32_R_SYM(rel[i].r_info);
            if (type == R_386_RELATIVE) {
                *ptr += base;
            } else if (type == R_386_GLOB_DAT || type == R_386_32) {
                if (symtab && strtab) {
                    uint32_t val = lookup_symbol(strtab + symtab[symidx].st_name);
                    if (val) *ptr = val;
                }
            }
        }
    }
    if (jmprel) {
        for (uint32_t i = 0; i < jmprelsz / sizeof(Elf32_Rel); i++) {
            uint32_t *ptr = (uint32_t *)(jmprel[i].r_offset + base);
            int type = ELF32_R_TYPE(jmprel[i].r_info);
            int symidx = ELF32_R_SYM(jmprel[i].r_info);
            if (type == R_386_JUMP_SLOT) {
                if (symtab && strtab) {
                    uint32_t val = lookup_symbol(strtab + symtab[symidx].st_name);
                    if (val) *ptr = val;
                }
            }
        }
    }
}

void ld_main(uint32_t *stack) {
    int argc = *stack;
    char **argv = (char**)(stack + 1);
    char **envp = (char**)(argv + argc + 1);
    char **e = envp;
    while (*e) e++;
    Elf32_auxv_t *auxv = (Elf32_auxv_t *)(e + 1);

    Elf32_Phdr *phdr = 0;
    int phnum = 0;
    uint32_t entry = 0;

    for (Elf32_auxv_t *av = auxv; av->a_type != 0; av++) {
        if (av->a_type == AT_PHDR) phdr = (Elf32_Phdr*)av->a_val;
        if (av->a_type == AT_PHNUM) phnum = av->a_val;
        if (av->a_type == AT_ENTRY) entry = av->a_val;
    }

    if (!phdr || !entry) {
        sys_print("ld-babson: failed to find PHDR or ENTRY\n");
        sys_exit();
    }

    sys_print("ld-babson: starting RTLD...\n");

    Elf32_Dyn *prog_dynamic = 0;
    for (int i = 0; i < phnum; i++) {
        if (phdr[i].type == PT_DYNAMIC) {
            prog_dynamic = (Elf32_Dyn *)phdr[i].vaddr;
            break;
        }
    }

    if (prog_dynamic) {
        char *strtab = 0;
        for (Elf32_Dyn *d = prog_dynamic; d->d_tag != DT_NULL; d++) {
            if (d->d_tag == DT_STRTAB) { strtab = (char *)d->d_un.d_ptr; break; }
        }

        if (strtab) {
            for (Elf32_Dyn *d = prog_dynamic; d->d_tag != DT_NULL; d++) {
                if (d->d_tag == DT_NEEDED) {
                    char *lib_name = strtab + d->d_un.d_val;
                    sys_print("ld-babson: loading "); sys_print(lib_name); sys_print("\n");
                    char full_path[256];
                    strcpy(full_path, "/tarfs/");
                    strcat(full_path, lib_name);
                    load_library(full_path);
                }
            }
        }
        
        sys_print("ld-babson: relocating libraries...\n");
        for (Library_t *l = libs_head; l; l = l->next) {
            relocate(l->base, l->dynamic);
        }
        sys_print("ld-babson: relocating main...\n");
        relocate(0, prog_dynamic);
    }
    
    sys_print("ld-babson: jump to "); print_hex(entry); sys_print("\n");
    typedef void (*entry_t)(void);
    entry_t main_entry = (entry_t)entry;
    asm volatile("mov %0, %%esp\njmp *%1\n" : : "r"(stack), "r"(main_entry));
}
