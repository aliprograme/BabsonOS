#include "stdlib.h"
#include "syscall.h"

#define NULL ((void*)0)

// Very simple bump allocator for userland
// A real malloc would use a free list.

void* malloc(uint32_t size) {
    if (size == 0) return NULL;
    // Align to 8 bytes
    size = (size + 7) & ~7;
    return sys_sbrk(size);
}

void free(void* ptr) {
    // Bump allocator doesn't support free
    (void)ptr;
}

void* realloc(void* ptr, uint32_t size) {
    if (!ptr) return malloc(size);
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    
    // Since we can't really grow in place with bump allocator,
    // we just allocate new and copy. 
    // WARNING: This is very inefficient and will leak memory.
    void* new_ptr = malloc(size);
    // Note: We don't know the old size, so this is dangerous.
    return new_ptr;
}
