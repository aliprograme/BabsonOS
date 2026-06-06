#ifndef EXEC_H
#define EXEC_H

#include "stdint.h"
#include "util.h" // For struct InterruptRegisters

// ELF structures (32-bit)
typedef struct {
    uint8_t  magic[4]; // 0x7F 'E' 'L' 'F'
    uint8_t  bits;    // 1 = 32-bit, 2 = 64-bit (we only support 32-bit)
    uint8_t  endian;  // 1 = little endian, 2 = big endian (we only support little endian)
    uint8_t  hdr_version; // ELF header version (should be 1)
    uint8_t  osabi; // OS ABI (0 = System V, 3 = Linux)
    uint8_t  pad[8]; // Padding to make the header 16 bytes
    uint16_t type; // 2 = executable file
    uint16_t machine; // 3 = x86
    uint32_t version; // ELF version (should be 1)
    uint32_t entry; // Entry point virtual address
    uint32_t phoff; // Program header table file offset
    uint32_t shoff; // Section header table file offset (not used by us)
    uint32_t flags; // Processor-specific flags (not used by us)
    uint16_t ehsize; // ELF header size (should be 52 for 32-bit)
    uint16_t phentsize; // Program header entry size (should be 32 for 32-bit)
    uint16_t phnum; // Number of program header entries
} __attribute__((packed)) Elf32_Ehdr;

typedef struct {
    uint32_t type; // Segment type (PT_LOAD, PT_INTERP, etc.)
    uint32_t offset; // Offset of the segment in the file
    uint32_t vaddr; // Virtual address to load the segment into
    uint32_t paddr; // Physical address (ignored by us)
    uint32_t filesz; // Size of the segment in the file
    uint32_t memsz; // Size of the segment in memory (can be larger than filesz if it needs zero-initialized data)
    uint32_t flags; // Segment flags (read/write/execute)
    uint32_t align; // Alignment (ignored by us, we will page-align segments ourselves)
} __attribute__((packed)) Elf32_Phdr;

#define PT_NULL    0
#define PT_LOAD    1
#define PT_DYNAMIC 2
#define PT_INTERP  3
#define PT_NOTE    4
#define PT_SHLIB   5
#define PT_PHDR    6

typedef struct {
    int32_t d_tag;
    union {
        uint32_t d_val;
        uint32_t d_ptr;
    } d_un;
} Elf32_Dyn;

#define DT_NULL     0
#define DT_NEEDED   1
#define DT_PLTRELSZ 2
#define DT_PLTGOT   3
#define DT_HASH     4
#define DT_STRTAB   5
#define DT_SYMTAB   6
#define DT_RELA     7
#define DT_RELASZ   8
#define DT_RELAENT  9
#define DT_STRSZ    10
#define DT_SYMENT   11
#define DT_INIT     12
#define DT_FINI     13
#define DT_SONAME   14
#define DT_RPATH    15
#define DT_SYMBOLIC 16
#define DT_REL      17
#define DT_RELSZ    18
#define DT_RELENT   19
#define DT_PLTREL   20
#define DT_DEBUG    21
#define DT_TEXTREL  22
#define DT_JMPREL   23

/* Auxiliary Vector Tags */
#define AT_NULL   0
#define AT_IGNORE 1
#define AT_EXECFD 2
#define AT_PHDR   3
#define AT_PHENT  4
#define AT_PHNUM  5
#define AT_PAGESZ 6
#define AT_BASE   7
#define AT_FLAGS  8
#define AT_ENTRY  9
#define AT_NOTELF 10
#define AT_UID    11
#define AT_EUID   12
#define AT_GID    13
#define AT_EGID   14

typedef struct {
    uint32_t a_type;
    union {
        uint32_t a_val;
    } a_un;
} Elf32_auxv_t;

typedef struct {
    uint32_t entry;
    uint32_t phdr_addr; // For AT_PHDR auxiliary vector entry 
    uint16_t phnum; // For AT_PHNUM auxiliary vector entry
    uint16_t phentsize;
    char interp[256];
    uint32_t base_addr;
    int has_interp;
} ElfInfo;

// ELF loader
int run_program(const char *filename);
int exec_current_task(const char *cmdline, struct InterruptRegisters *regs);

#endif
