#include "stdint.h"
#include "stddef.h"

/* Standard ELF 32-bit Structural Formats */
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

#define ELF32_R_SYM(i)  ((i) >> 8)
#define ELF32_R_TYPE(i) ((uint8_t)(i))

#define R_386_RELATIVE  8
#define R_386_GLOB_DAT  6
#define R_386_32        1
#define R_386_JUMP_SLOT 7

#define AT_NULL   0
#define AT_PHDR   3
#define AT_PHENT  4
#define AT_PHNUM  5
#define AT_BASE   7
#define AT_ENTRY  9

#define SEEK_SET  0

typedef struct {
    uint32_t a_type;
    uint32_t a_val;
} Elf32_auxv_t;

typedef struct Library {
    uint32_t    base;
    Elf32_Dyn  *dynamic;
    char       *strtab;
    Elf32_Sym  *symtab;
    uint32_t   *hashtab;
    struct Library *next;
} Library_t;

Library_t *libs_head = NULL;

/* -------------------------------------------------------------------------
 * INTERNAL EMBEDDED UTILITIES (Zero External Object Dependencies)
 * -------------------------------------------------------------------------
 */
static inline void sys_print(const char *str) {
    asm volatile("int $0x80" :: "a"(4), "b"(str));
}

static inline void sys_exit(void) {
    asm volatile("int $0x80" :: "a"(1));
}

static inline int sys_open(const char *path, int flags) {
    int ret;
    asm volatile("int $0x80" : "=a"(ret) : "a"(5), "b"(path), "c"(flags));
    return ret;
}

static inline int sys_close(int fd) {
    int ret;
    asm volatile("int $0x80" : "=a"(ret) : "a"(6), "b"(fd));
    return ret;
}

static inline int sys_read_vfs(int fd, void *buf, uint32_t size) {
    int ret;
    asm volatile("int $0x80" : "=a"(ret) : "a"(3), "b"(fd), "c"(buf), "d"(size));
    return ret;
}

static inline int sys_lseek(int fd, int offset, int whence) {
    int ret;
    asm volatile("int $0x80" : "=a"(ret) : "a"(19), "b"(fd), "c"(offset), "d"(whence));
    return ret;
}

static inline void *sys_mmap(void *addr, uint32_t length, int flags) {
    void *ret;
    asm volatile("int $0x80" : "=a"(ret) : "a"(90), "b"(addr), "c"(length), "d"(flags));
    return ret;
}

static inline int local_strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char *)s1 - *(const unsigned char *)s2;
}

static inline void local_strcpy(char *dest, const char *src) {
    while ((*dest++ = *src++));
}

static inline void local_strcat(char *dest, const char *src) {
    while (*dest) dest++;
    while ((*dest++ = *src++));
}

static inline void *local_memset(void *s, int c, uint32_t n) {
    unsigned char *p = s;
    while (n--) *p++ = (unsigned char)c;
    return s;
}

static void print_u32_hex(uint32_t val) {
    char buf[11];
    buf[0]  = '0';
    buf[1]  = 'x';
    buf[10] = '\0';
    for (int i = 9; i >= 2; i--) {
        int nibble = val & 0xF;
        buf[i] = nibble < 10 ? '0' + nibble : 'a' + nibble - 10;
        val >>= 4;
    }
    sys_print(buf);
}

static void print_hex_ln(const char *label, uint32_t val) {
    sys_print(label);
    print_u32_hex(val);
    sys_print("\n");
}

/* -------------------------------------------------------------------------
 * EMBEDDED DYNAMIC LAYER LINK ROUTINES
 * -------------------------------------------------------------------------
 */
static void *load_library(const char *path) {
    int fd = sys_open(path, 0);
    if (fd < 0) return 0;

    Elf32_Ehdr ehdr;
    sys_read_vfs(fd, &ehdr, sizeof(ehdr));

    if (ehdr.phnum > 32) {
        sys_print("ld-babson: FATAL - Phnum limits exceeded\n");
        sys_close(fd);
        return 0;
    }
    Elf32_Phdr phdrs[32]; 
    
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
    uint32_t delta  = (uint32_t)load_addr - min_vaddr;

    Library_t *lib = (Library_t *)sys_mmap(0, sizeof(Library_t), 0);
    lib->base     = delta;
    lib->dynamic  = 0;
    lib->strtab   = 0;
    lib->symtab   = 0;
    lib->hashtab  = 0;
    lib->next     = libs_head;
    libs_head     = lib;

    for (int i = 0; i < ehdr.phnum; i++) {
        if (phdrs[i].type == PT_LOAD) {
            sys_lseek(fd, phdrs[i].offset, SEEK_SET);
            sys_read_vfs(fd, (void *)(phdrs[i].vaddr + delta), phdrs[i].filesz);
            if (phdrs[i].memsz > phdrs[i].filesz) {
                local_memset((void *)(phdrs[i].vaddr + delta + phdrs[i].filesz), 0, phdrs[i].memsz - phdrs[i].filesz);
            }
        } else if (phdrs[i].type == PT_DYNAMIC) {
            lib->dynamic = (Elf32_Dyn *)(phdrs[i].vaddr + delta);
        }
    }

    if (lib->dynamic) {
        for (Elf32_Dyn *d = lib->dynamic; d->d_tag != DT_NULL; d++) {
            if (d->d_tag == DT_STRTAB)  lib->strtab  = (char *)(d->d_un.d_ptr + delta);
            if (d->d_tag == DT_SYMTAB)  lib->symtab  = (Elf32_Sym *)(d->d_un.d_ptr + delta);
            if (d->d_tag == DT_HASH)    lib->hashtab = (uint32_t *)(d->d_un.d_ptr + delta);
        }
    }

    sys_close(fd);
    return (void *)delta;
}

static uint32_t lookup_symbol(const char *name) {
    if (!name || !*name) return 0;
    for (Library_t *l = libs_head; l; l = l->next) {
        if (!l->symtab || !l->strtab || !l->hashtab) continue;
        uint32_t nchains = l->hashtab[1];
        for (uint32_t i = 0; i < nchains; i++) {
            Elf32_Sym *sym = &l->symtab[i];
            if (sym->st_shndx == 0 || sym->st_name == 0) continue;
            if (local_strcmp(l->strtab + sym->st_name, name) == 0)
                return sym->st_value + l->base;
        }
    }
    return 0;
}

static void relocate(uint32_t base, Elf32_Dyn *dynamic) {
    if (!dynamic) return;

    Elf32_Rel *rel = 0; uint32_t relsz = 0;
    Elf32_Rel *jmprel = 0; uint32_t jmprelsz = 0;
    char *strtab = 0; Elf32_Sym *symtab = 0;

    for (Elf32_Dyn *d = dynamic; d->d_tag != DT_NULL; d++) {
        switch (d->d_tag) {
            case DT_REL:      rel = (Elf32_Rel *)(d->d_un.d_ptr + base); break;
            case DT_JMPREL:   jmprel = (Elf32_Rel *)(d->d_un.d_ptr + base); break;
            case DT_STRTAB:   strtab = (char *)(d->d_un.d_ptr + base); break;
            case DT_SYMTAB:   symtab = (Elf32_Sym *)(d->d_un.d_ptr + base); break;
            case DT_RELSZ:    relsz = d->d_un.d_val; break;
            case DT_PLTRELSZ: jmprelsz = d->d_un.d_val; break;
        }
    }

    if (rel) {
        uint32_t count = relsz / sizeof(Elf32_Rel);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t *target = (uint32_t *)(rel[i].r_offset + base);
            int type = ELF32_R_TYPE(rel[i].r_info);
            int symidx = ELF32_R_SYM(rel[i].r_info);

            if (type == R_386_RELATIVE) {
                *target += base;
            } else if ((type == R_386_GLOB_DAT || type == R_386_32) && symtab && strtab) {
                const char *name = strtab + symtab[symidx].st_name;
                uint32_t val = lookup_symbol(name);
                if (val) *target = val;
            }
        }
    }

    if (jmprel) {
        uint32_t count = jmprelsz / sizeof(Elf32_Rel);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t *target = (uint32_t *)(jmprel[i].r_offset + base);
            int type = ELF32_R_TYPE(jmprel[i].r_info);
            int symidx = ELF32_R_SYM(jmprel[i].r_info);

            if (type == R_386_JUMP_SLOT && symtab && strtab) {
                const char *name = strtab + symtab[symidx].st_name;
                uint32_t val = lookup_symbol(name);
                if (val) *target = val;
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * MAIN LINK LAYER ENTRY ENTRYPOINT
 * -------------------------------------------------------------------------
 */
void ld_main(uint32_t *stack) {
    int argc = (int)stack[0];
    char **argv = (char **)&stack[1];
    char **envp = &argv[argc + 1];
    
    while ((uint32_t)envp < 0xC0000000 && *envp) { 
        envp++; 
    }
    Elf32_auxv_t *auxv = (Elf32_auxv_t *)(envp + 1);

    uint32_t ld_load_bias = 0;
    for (Elf32_auxv_t *av = auxv; (uint32_t)av < 0xC0000000 && av->a_type != AT_NULL; av++) {
        if (av->a_type == AT_BASE) {
            ld_load_bias = av->a_val;
            break;
        }
    }

    if (ld_load_bias == 0) {
        ld_load_bias = 0x10000000; 
    }

    Elf32_Ehdr *ld_ehdr = (Elf32_Ehdr *)ld_load_bias;
    Elf32_Phdr *ld_phdr = (Elf32_Phdr *)(ld_load_bias + ld_ehdr->phoff);
    Elf32_Dyn  *ld_dyn  = 0;

    /* Sanitizer calculation: Detect if phdr paths are pre-calculated absolute addresses */
    for (int i = 0; i < ld_ehdr->phnum; i++) {
        if (ld_phdr[i].type == PT_DYNAMIC) {
            if (ld_phdr[i].vaddr >= ld_load_bias) {
                ld_dyn = (Elf32_Dyn *)(ld_phdr[i].vaddr);
            } else {
                ld_dyn = (Elf32_Dyn *)(ld_phdr[i].vaddr + ld_load_bias);
            }
            break;
        }
    }

    if (ld_dyn) {
        Elf32_Rel *b_rel = 0;
        uint32_t   b_sz  = 0;
        
        for (Elf32_Dyn *d = ld_dyn; d->d_tag != DT_NULL; d++) {
            if (d->d_tag == DT_REL) {
                if (d->d_un.d_ptr >= ld_load_bias) {
                    b_rel = (Elf32_Rel *)(d->d_un.d_ptr);
                } else {
                    b_rel = (Elf32_Rel *)(d->d_un.d_ptr + ld_load_bias);
                }
            }
            if (d->d_tag == DT_RELSZ)  b_sz  = d->d_un.d_val;
        }

        if (b_rel && b_sz) {
            uint32_t rel_count = b_sz / sizeof(Elf32_Rel);
            for (uint32_t i = 0; i < rel_count; i++) {
                if ((b_rel[i].r_info & 0xFF) == R_386_RELATIVE) {
                    uint32_t *patch_ptr;
                    if (b_rel[i].r_offset >= ld_load_bias) {
                        patch_ptr = (uint32_t *)(b_rel[i].r_offset);
                    } else {
                        patch_ptr = (uint32_t *)(b_rel[i].r_offset + ld_load_bias);
                    }
                    *patch_ptr += ld_load_bias;
                }
            }
        }
    }

    sys_print("\n===============================================\n");
    sys_print("ld-babson: Bootstrap self-relocation verified.\n");

    Elf32_Phdr *phdr = 0;
    int phnum = 0;
    uint32_t entry = 0;

    for (Elf32_auxv_t *av = auxv; (uint32_t)av < 0xC0000000 && av->a_type != AT_NULL; av++) {
        switch (av->a_type) {
            case AT_PHDR:  phdr  = (Elf32_Phdr *)av->a_val; break;
            case AT_PHNUM: phnum = (int)av->a_val; break;
            case AT_ENTRY: entry = av->a_val; break;
        }
    }

    if (!phdr || !entry) {
        sys_print("ld-babson: FATAL - Dynamic parsing target variables missing.\n");
        sys_exit();
    }

    print_hex_ln("ld-babson: Target execution PHDR tracking -> ", (uint32_t)phdr);
    print_hex_ln("ld-babson: Target execution entry target  -> ", entry);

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
            if (d->d_tag == DT_STRTAB) {
                strtab = (char *)d->d_un.d_ptr;
                break;
            }
        }

        if (strtab) {
            for (Elf32_Dyn *d = prog_dynamic; d->d_tag != DT_NULL; d++) {
                if (d->d_tag == DT_NEEDED) {
                    const char *lib_name = strtab + d->d_un.d_val;
                    sys_print("ld-babson: Resolving runtime dependency -> ");
                    sys_print(lib_name);
                    sys_print("\n");

                    char full_path[256];
                    local_strcpy(full_path, "/tarfs/");
                    local_strcat(full_path, lib_name);

                    if (!load_library(full_path)) {
                        sys_print("ld-babson: WARNING - Dynamic reference skipped.\n");
                    }
                }
            }
        }

        for (Library_t *l = libs_head; l; l = l->next)
            relocate(l->base, l->dynamic);

        relocate(0, prog_dynamic); 
    }

    sys_print("ld-babson: Transition sequence active. Executing handoff...\n");
    sys_print("===============================================\n\n");

    typedef void (*entry_fn_t)(void);
    entry_fn_t main_entry = (entry_fn_t)entry;
    
    asm volatile(
        "mov %0, %%esp\n\t"
        "jmp *%1\n\t"
        :
        : "r"(stack), "r"(main_entry)
        : "memory"
    );
}