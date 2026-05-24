#ifndef EXEC_H
#define EXEC_H

#include "stdint.h"
#include "util.h" // For struct InterruptRegisters

// ELF structures (32-bit)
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
} __attribute__((packed)) Elf32_Ehdr;

typedef struct {
    uint32_t type;
    uint32_t offset;
    uint32_t vaddr;
    uint32_t paddr;
    uint32_t filesz;
    uint32_t memsz;
    uint32_t flags;
    uint32_t align;
} __attribute__((packed)) Elf32_Phdr;

// ELF loader
int run_program(const char *filename);
int exec_current_task(const char *cmdline, struct InterruptRegisters *regs);

#endif
