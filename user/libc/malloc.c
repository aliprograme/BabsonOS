#include "stdlib.h"
#include "syscall.h"
#include "string.h"

typedef struct block_header {
    uint32_t size;        // Size of the usable memory in the block
    int free;             // 1 if free, 0 if used
    struct block_header *next;
} block_header_t;

#define BLOCK_HEADER_SIZE sizeof(block_header_t)

static block_header_t *free_list = NULL;

// Find a free block that fits size
static block_header_t* find_free_block(uint32_t size) {
    block_header_t *current = free_list;
    while (current) {
        if (current->free && current->size >= size) {
            return current;
        }
        current = current->next;
    }
    return NULL;
}

// Request more memory from kernel
static block_header_t* request_space(uint32_t size) {
    void *request = sys_sbrk(size + BLOCK_HEADER_SIZE);
    if (request == (void*)-1) return NULL;
    
    block_header_t *block = (block_header_t*)request;
    block->size = size;
    block->next = NULL;
    block->free = 0;
    return block;
}

// Split a block if it's large enough to accommodate another block
static void split_block(block_header_t *block, uint32_t size) {
    if (block->size >= size + BLOCK_HEADER_SIZE + 8) {
        block_header_t *new_block = (block_header_t*)((unsigned char*)(block + 1) + size);
        new_block->size = block->size - size - BLOCK_HEADER_SIZE;
        new_block->free = 1;
        new_block->next = block->next;
        
        block->size = size;
        block->next = new_block;
    }
}

void* malloc(uint32_t size) {
    if (size == 0) return NULL;
    
    // Align to 8 bytes
    size = (size + 7) & ~7;
    
    block_header_t *block;
    
    if (!free_list) {
        block = request_space(size);
        if (!block) return NULL;
        free_list = block;
    } else {
        block = find_free_block(size);
        if (!block) {
            block = request_space(size);
            if (!block) return NULL;
            // Add to end of list
            block_header_t *last = free_list;
            while (last->next) last = last->next;
            last->next = block;
        } else {
            // Found a block, mark it used
            block->free = 0;
            split_block(block, size);
        }
    }
    
    return (void*)(block + 1);
}

void free(void* ptr) {
    if (!ptr) return;
    
    block_header_t *block = (block_header_t*)ptr - 1;
    block->free = 1;
    
    // Coalesce adjacent free blocks
    block_header_t *current = free_list;
    while (current && current->next) {
        if (current->free && current->next->free) {
            current->size += current->next->size + BLOCK_HEADER_SIZE;
            current->next = current->next->next;
        } else {
            current = current->next;
        }
    }
}

void* realloc(void* ptr, uint32_t size) {
    if (!ptr) return malloc(size);
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    
    block_header_t *block = (block_header_t*)ptr - 1;
    if (block->size >= size) {
        // Potentially split if now it's too big
        split_block(block, (size + 7) & ~7);
        return ptr;
    }
    
    void *new_ptr = malloc(size);
    if (!new_ptr) return NULL;
    
    memcpy(new_ptr, ptr, block->size);
    free(ptr);
    return new_ptr;
}

void* calloc(uint32_t nmemb, uint32_t size) {
    uint32_t total = nmemb * size;
    void *ptr = malloc(total);
    if (ptr) memset(ptr, 0, total);
    return ptr;
}
