#ifndef KMALLOC_H
#define KMALLOC_H


#include "stdint.h"

// -----------------------------------------------------------------------------
// kmallocInit
// -----------------------------------------------------------------------------
// One-time early-boot initialization. Sets up the kernel heap metadata,
// commits the initial physical backing pages, and creates the first free block.
// Must be called AFTER paging is enabled but BEFORE any kmalloc() calls.
// -----------------------------------------------------------------------------
void kmallocInit(uint32_t initialHeapSize);

// -----------------------------------------------------------------------------
// changeHeapSize
// -----------------------------------------------------------------------------
// Low-level page-commit routine. Expands (or conceptually shrinks) the virtual
// heap by mapping/unmapping physical page frames via the page tables.
// 'newSize' is the NEW TOTAL committed heap size in bytes, not a delta.
// -----------------------------------------------------------------------------
void changeHeapSize(uint32_t newSize);


// -----------------------------------------------------------------------------
// kmalloc / kfree / kcalloc / krealloc
// -----------------------------------------------------------------------------
// Standard kernel heap API. All user pointers are aligned to 16 bytes.
// kcalloc() guarantees zero-initialized memory.
// krealloc() preserves existing data up to min(old,new) size.
// -----------------------------------------------------------------------------
void* kmalloc(uint32_t size);
void  kfree(void* ptr);
void* kcalloc(uint32_t num, uint32_t size);
void* krealloc(void* ptr, uint32_t newSize);

// -----------------------------------------------------------------------------
// kmalloc_debug_dump
// -----------------------------------------------------------------------------
// Diagnostic routine that traverses the entire heap and prints statistics.
// Call this from a kernel console command or panic handler.
// -----------------------------------------------------------------------------
void kmalloc_debug_dump(void);

#endif
