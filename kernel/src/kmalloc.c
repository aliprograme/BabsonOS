#include "util.h"       // For CEIL_DIV, panic, memset, memcpy, etc.
#include "memory.h"     // For pmmAllocPageFrame, memMapPage, PAGE_FLAG_WRITE
#include "kmalloc.h"
#include "stdio.h"      // For printf in debug dump


// ============================================================================
//  KERNEL HEAP ALLOCATOR -- DESIGN OVERVIEW
// ============================================================================
// This is an Explicit Free List allocator. Every chunk of heap memory,
// whether allocated or free, is preceded by a KmallocBlock header. Blocks are
// stored in a sorted doubly-linked list by virtual address. This allows:
//
//   1. O(N) first-fit allocation (simple, deterministic).
//   2. O(1) coalescing on free() by inspecting neighbors.
//   3. Corruption detection via magic-number sentinels.
//   4. Runtime debugging by walking the entire heap structure.
//
// Heap Layout of a Single Block:
//   +------------------+----------------------------------+-----------+
//   | KmallocBlock     | User Data (returned pointer)     | Padding   |
//   | Header           |                                  | (align)   |
//   +------------------+----------------------------------+-----------+
//   ^ heapStart        ^ BLOCK_TO_PTR(header)               ^ next block
//
// ============================================================================

// --- Configuration ---------------------------------------------------------

// Magic number placed in every block header. If kfree() sees a different
// value, we know the heap is corrupt (buffer overflow, double-free, etc.).
#define KMALLOC_MAGIC      0xDEADBEEF

// Minimum size of a split remainder block. Must be large enough to hold the
// KmallocBlock header plus a minimal amount of usable free space.
#define MIN_BLOCK_SIZE     64

// All returned user pointers are aligned to this boundary. 16 bytes satisfies
// most CPU alignment requirements (SSE, cache lines, standard structs).
#define KMALLOC_ALIGNMENT  16

// Granularity of heap expansion. We grow by 64 KB (16 pages) at a time to
// amortize the cost of page-table manipulation. Large allocations override
// this and expand by exactly what they need.
#define HEAP_EXPAND_SIZE   0x10000

// --- Helper Macros ---------------------------------------------------------

// Round 'val' up to the next multiple of 'align'. align MUST be a power of 2.
// Bit-magic: adds (align-1), then masks off the low bits.
#define ALIGN_UP(val, align) (((val) + (align) - 1) & ~((align) - 1))

// Total on-disk size of a block given a user request. Includes header,
// requested bytes, and trailing alignment padding so the NEXT block is aligned.
#define BLOCK_SIZE(req) ALIGN_UP(sizeof(KmallocBlock) + (req), KMALLOC_ALIGNMENT)

// Convert a block header address to the user-visible data pointer.
#define BLOCK_TO_PTR(block) ((void*)((uint32_t)(block) + sizeof(KmallocBlock)))

// Convert a user pointer (from kmalloc) back to its block header.
// This is how kfree() knows which metadata to update.
#define PTR_TO_BLOCK(ptr)   ((KmallocBlock*)((uint32_t)(ptr) - sizeof(KmallocBlock)))

// --- Data Structures ---------------------------------------------------------

// Every allocation (and every free gap) is book-ended by this header.
// The list is ordered by ascending virtual address.
typedef struct KmallocBlock {
    uint32_t            magic;   // Corruption-detection sentinel
    uint32_t            size;    // Total bytes: header + data + pad
    uint32_t            used;    // true = allocated, false = free
    struct KmallocBlock* next;   // Higher-address neighbor in heap
    struct KmallocBlock* prev;   // Lower-address neighbor in heap
    uint32_t            reserved[3]; // 20: Padding to exactly 32 bytes
} KmallocBlock;

// --- Global State ------------------------------------------------------------

// Virtual base address where the kernel heap begins. Set once by kmallocInit().
// Typically defined in your linker script/memory map (e.g., 0xC0400000).
static uint32_t heapStart = 0;

// Total committed virtual memory size in bytes. Tracks how much of the heap
// is backed by actual physical page frames.
static uint32_t heapSize = 0;

// High-water threshold. Reserved for future watermark-based expansion.
// Currently unused but kept for API stability.
static uint32_t threshold = 0;

// Safety flag. If false, kmalloc() refuses to operate. Prevents use of
// uninitialized heap metadata.
static bool kmallocInitialized = false;

// Head of the address-ordered block list (lowest virtual address).
static KmallocBlock* heapHead = NULL;

// Tail of the block list (highest virtual address). Used for O(1) append
// when expanding the heap.
static KmallocBlock* heapTail = NULL;

// --- Forward Declarations ----------------------------------------------------
static void   heapExpand(uint32_t minimumRequired);
static void   blockCoalesce(KmallocBlock* block);
static void   validateBlock(KmallocBlock* block, const char* context);

// ============================================================================
// PUBLIC API: kmallocInit
// ============================================================================
// Prepares the kernel heap subsystem for use. This commits physical RAM,
// initializes the first free block spanning the entire initial region, and
// links it into the global block list.
//
// Parameter:
//   initialHeapSize - Total bytes to commit upfront. Should be page-aligned.
// ============================================================================
void kmallocInit(uint32_t initialHeapSize) {
    // Store the fixed virtual base address for the kernel heap.
    // KERNEL_MALLOC is a constant from your memory map / linker script.
    heapStart = KERNEL_MALLOC;

    // Reset committed size to zero. We will set it properly via changeHeapSize().
    heapSize = 0;

    // Reset threshold watermark to zero.
    threshold = 0;

    // Mark the allocator as initialized. From this point forward, kmalloc()
    // and kfree() are legal to call (though the heap is empty until the
    // next line completes).
    kmallocInitialized = true;

    // Commit physical page frames for the initial heap region.
    // changeHeapSize() walks the page tables and maps new frames. It also
    // updates the global 'heapSize' variable to 'initialHeapSize'.
    changeHeapSize(initialHeapSize);

    // Cast the very first byte of heap virtual memory to a block header.
    // This block initially represents the entire heap as one big free region.
    KmallocBlock* initialBlock = (KmallocBlock*)heapStart;

    // Initialize the header fields of the solitary free block.
    initialBlock->magic = KMALLOC_MAGIC;      // Mark as valid for future checks
    initialBlock->size  = initialHeapSize;  // Owns the whole committed region
    initialBlock->used  = false;            // Available for allocation
    initialBlock->next  = NULL;             // No higher neighbor yet
    initialBlock->prev  = NULL;             // No lower neighbor yet

    // The list currently contains exactly one block, so it is both head
    // and tail simultaneously.
    heapHead = initialBlock;
    heapTail = initialBlock;
}

// ============================================================================
// PUBLIC API: kmalloc
// ============================================================================
// Allocates a contiguous, aligned region of kernel heap memory.
//
// Algorithm: First-Fit with splitting.
//   1. Walk the block list from lowest to highest address.
//   2. Find the first free block whose size >= required total block size.
//   3. If the block is significantly larger than needed, split it into an
//      allocated front block and a free rear remainder.
//   4. If no block is large enough, expand the heap and retry once.
//
// Parameter:
//   size - Bytes requested by the caller.
//
// Returns:
//   Aligned user pointer, or NULL on failure (out of memory).
// ============================================================================
void* kmalloc(uint32_t size) {
    // Reject zero-size allocations. Allowing them complicates the free-list
    // invariant and provides no useful semantics.
    if (size == 0) {
        return NULL;
    }

    // Defensive programming: refuse to operate if the heap was never set up.
    // A real kernel would panic here because it indicates a boot-order bug.
    if (!kmallocInitialized) {
        return NULL;
    }

    // Compute the total on-disk size we need: header + user bytes + alignment.
    uint32_t requiredSize = BLOCK_SIZE(size);

    // -------------------------------------------------------------------------
    // FIRST-FIT SEARCH
    // -------------------------------------------------------------------------
    // Start at the lowest-address block and walk forward through the list.
    KmallocBlock* current = heapHead;

    while (current != NULL) {
        // Paranoid consistency check. If a previous buffer overflow scribbled
        // over this header, we want to detect it NOW rather than later.
        validateBlock(current, "kmalloc scan");

        // Check two conditions: block must be free, and it must be big enough.
        if (!current->used && current->size >= requiredSize) {
            // -----------------------------------------------------------------
            // SPLITTING (optional optimization)
            // -----------------------------------------------------------------
            // Only split if the leftover portion is large enough to become a
            // valid independent free block. This prevents unusable "slivers".
            if (current->size >= requiredSize + MIN_BLOCK_SIZE) {
                // Calculate where the new remainder block will live.
                // It starts exactly 'requiredSize' bytes after current header.
                KmallocBlock* newBlock = (KmallocBlock*)((uint32_t)current + requiredSize);

                // Initialize the remainder block's header.
                newBlock->magic = KMALLOC_MAGIC;
                newBlock->size  = current->size - requiredSize; // Leftover bytes
                newBlock->used  = false;                        // Still free
                newBlock->next  = current->next;                  // Inherit next
                newBlock->prev  = current;                        // Backlink to us

                // If current had a next neighbor, update its prev pointer.
                if (current->next != NULL) {
                    current->next->prev = newBlock;
                } else {
                    // current was the tail. The new remainder becomes the tail
                    // because it is now the highest-address block.
                    heapTail = newBlock;
                }

                // Link current block forward to the new remainder.
                current->next = newBlock;

                // current now owns exactly the requested bytes, no more.
                current->size = requiredSize;
            }

            // Mark the chosen block as in-use.
            current->used = true;

            // Return the pointer to the user-data region, skipping the header.
            return BLOCK_TO_PTR(current);
        }

        // Advance to the next higher-address block in the heap.
        current = current->next;
    }

    // -------------------------------------------------------------------------
    // EXPANSION PATH
    // -------------------------------------------------------------------------
    // No existing free block satisfied the request. Grow the heap by mapping
    // more physical pages, append a new free block, and retry allocation.
    heapExpand(requiredSize);

    // Recursive retry. If this fails, the system is genuinely out of RAM.
    return kmalloc(size);
}

// ============================================================================
// PUBLIC API: kfree
// ============================================================================
// Releases a previously allocated block back to the heap.
//
// Parameter:
//   ptr - Pointer returned by kmalloc/kcalloc/krealloc. NULL is explicitly
//         allowed and is treated as a no-op (standard C behavior).
// ============================================================================
void kfree(void* ptr) {
    // Standard C free(NULL) is a safe no-op. This protects callers who
    // conditionally allocate resources.
    if (ptr == NULL) {
        return;
    }

    // Guard against freeing before initialization (boot-order bug).
    if (!kmallocInitialized) {
        return;
    }

    // Recover the block header by subtracting the header size from the
    // user pointer. This relies on the invariant that kmalloc() always
    // returned BLOCK_TO_PTR(header).
    KmallocBlock* block = PTR_TO_BLOCK(ptr);

    // Verify the block is within heap bounds and hasn't been corrupted.
    validateBlock(block, "kfree");

    // Detect double-free: if already marked free, something is very wrong.
    // In a production kernel this should trigger a panic with a backtrace.
    if (!block->used) {
        printf("Double free detected at 0x%x \n", block);
        __asm__ __volatile__("hlt");
        // return;
    }

    // Mark the block as free so future kmalloc() scans can reuse it.
    block->used = false;

    // Merge with adjacent free neighbors to combat fragmentation.
    // This may update heapHead/heapTail if blocks at the ends merge.
    blockCoalesce(block);
}

// ============================================================================
// PUBLIC API: kcalloc
// ============================================================================
// Allocates memory for an array and guarantees all bytes are zero.
//
// Parameters:
//   num  - Number of elements.
//   size - Size of each element in bytes.
//
// Returns:
//   Zeroed pointer, or NULL on failure or integer overflow.
// ============================================================================
void* kcalloc(uint32_t num, uint32_t size) {
    // Security: detect multiplication overflow before it happens.
    // If size is non-zero and num > (MAX / size), the product overflows.
    if (size != 0 && num > (0xFFFFFFFF / size)) {
        return NULL;
    }

    uint32_t total = num * size;
    void* ptr = kmalloc(total);

    if (ptr != NULL) {
        // Zero every byte. memset() should be provided by your kernel's
        // standard library (string.c / util.c).
        memset(ptr, 0, total);
    }

    return ptr;
}

// ============================================================================
// PUBLIC API: krealloc
// ============================================================================
// Resizes an existing allocation, preserving as much old data as fits.
//
// Parameters:
//   ptr     - Existing allocation, or NULL (behaves like kmalloc).
//   newSize - Desired new size in bytes.
//
// Returns:
//   Pointer to the new block, or NULL on failure. If failure, the original
//   block is NOT freed (standard C realloc semantics).
// ============================================================================
void* krealloc(void* ptr, uint32_t newSize) {
    // If ptr is NULL, realloc degenerates to malloc.
    if (ptr == NULL) {
        return kmalloc(newSize);
    }

    // If newSize is zero, realloc degenerates to free.
    if (newSize == 0) {
        kfree(ptr);
        return NULL;
    }

    // Recover the block header and validate it.
    KmallocBlock* block = PTR_TO_BLOCK(ptr);
    validateBlock(block, "krealloc");

    // Allocate the new block first. If this fails, we must preserve the
    // old block per standard semantics.
    void* newPtr = kmalloc(newSize);
    if (newPtr == NULL) {
        return NULL;
    }

    // Determine how much data to copy. We cannot exceed either the old
    // usable size or the new usable size.
    uint32_t oldUserSize = block->size - sizeof(KmallocBlock);
    if (oldUserSize > newSize) {
        oldUserSize = newSize;
    }

    // Copy bytes from old location to new location.
    memcpy(newPtr, ptr, oldUserSize);

    // Only after the copy succeeds do we release the old block.
    kfree(ptr);

    return newPtr;
}

// ============================================================================
// PUBLIC API: kmalloc_debug_dump
// ============================================================================
// Diagnostic helper. Walks the entire heap, validates every header, and
// prints used vs. free metrics to your standard kernel output stream.
// ============================================================================
void kmalloc_debug_dump(void) {
    KmallocBlock* current = heapHead;
    uint32_t blockIndex = 0;
    uint32_t totalUsed = 0;
    uint32_t totalFree = 0;

    printf("Index  |  Status  |  Start Addr  |  Total Block Size (Inc. Header)\n");
    printf("-------|----------|--------------|-------------------------------\n");

    // Iterate the entire address-ordered list.
    while (current != NULL) {
        validateBlock(current, "debug_dump");

        // Accumulate statistics and print block summary
        printf(" [%d]   |  %s    |  0x%x  |  %d bytes\n", 
               blockIndex, 
               current->used ? "USED" : "FREE", 
               (uint32_t)current, 
               current->size);

        if (current->used) {
            totalUsed += current->size;
        } else {
            totalFree += current->size;
        }

        // Advance to next block.
        current = current->next;
        blockIndex++;
    }

    printf("------------------------------------------------------------\n");
    printf("Total Blocks: %d\n", blockIndex);
    printf("Committed Virtual Memory: %d KB\n", heapSize / 1024);
    printf("Active Allocations (Used): %d bytes\n", totalUsed);
    printf("Available Space (Free):    %d bytes\n", totalFree);
}

// ============================================================================
// INTERNAL: heapExpand
// ============================================================================
// Grows the committed heap virtual memory by requesting more physical page
// frames from the PMM and mapping them into the kernel page tables.
// Called automatically when kmalloc's first-fit search fails.
//
// Parameter:
//   minimumRequired - The allocation size that triggered expansion.
// ============================================================================
static void heapExpand(uint32_t minimumRequired) {
    // Remember the old boundary. The new free block will start here.
    uint32_t oldSize = heapSize;

    // Choose an expansion quantum. We take the larger of the default chunk
    // size or the immediate requirement. This prevents repeated expensive
    // page-table walks for large singular allocations.
    uint32_t expandBy = HEAP_EXPAND_SIZE;
    if (minimumRequired > expandBy) {
        expandBy = minimumRequired;
    }

    // Round the new total up to a page boundary (4096 bytes).
    // changeHeapSize() operates on page-aligned totals.
    uint32_t newTotal = oldSize + expandBy;
    newTotal = ALIGN_UP(newTotal, 0x1000);

    // Commit physical frames. This updates the global 'heapSize' internally.
    changeHeapSize(newTotal);

    // Create a new block header at the old heap boundary.
    KmallocBlock* newBlock = (KmallocBlock*)(heapStart + oldSize);

    // Initialize the new region as one big free block.
    newBlock->magic = KMALLOC_MAGIC;
    newBlock->size  = newTotal - oldSize;  // Exactly the newly added bytes
    newBlock->used  = false;
    newBlock->next  = NULL;                // No higher neighbor yet
    newBlock->prev  = heapTail;            // Link to current end of list

    // If the heap was non-empty, splice this new block onto the tail.
    if (heapTail != NULL) {
        heapTail->next = newBlock;

        // If the old tail was already free, merge them immediately so we
        // never have two adjacent free blocks in the list.
        if (!heapTail->used) {
            // Absorb newBlock into heapTail.
            heapTail->size += newBlock->size;
            heapTail->next = NULL;  // newBlock is logically gone

            // heapTail already points to the merged block; do not update it.
        } else {
            // Old tail was in-use, so newBlock becomes the new tail.
            heapTail = newBlock;
        }
    } else {
        // Defensive: if the heap list was empty (shouldn't happen after init),
        // establish this block as both head and tail.
        heapHead = newBlock;
        heapTail = newBlock;
    }
}

// ============================================================================
// INTERNAL: blockCoalesce
// ============================================================================
// Merges a newly freed block with its immediate free neighbors.
// This is the primary defense against external fragmentation.
//
// Parameter:
//   block - The block that was just freed.
// ============================================================================
static void blockCoalesce(KmallocBlock* block) {
    // --- Merge with Next Neighbor ---
    // If the higher-address neighbor exists and is free, absorb it.
    if (block->next != NULL && !block->next->used) {
        validateBlock(block->next, "coalesce next");

        // Absorb next block's total size into current block.
        block->size += block->next->size;

        // Bypass next block in the linked list.
        block->next = block->next->next;

        // If we just removed the tail, update the global tail pointer.
        if (block->next == NULL) {
            heapTail = block;
        } else {
            // Otherwise fix the backlink of the new next block.
            block->next->prev = block;
        }
    }

    // --- Merge with Previous Neighbor ---
    // If the lower-address neighbor exists and is free, absorb current
    // block upward into it. This is more efficient than the reverse.
    if (block->prev != NULL && !block->prev->used) {
        validateBlock(block->prev, "coalesce prev");

        // Absorb current block's size into previous block.
        block->prev->size += block->size;

        // Bypass current block in the linked list.
        block->prev->next = block->next;

        // If current was the tail, previous becomes the new tail.
        if (block->next == NULL) {
            heapTail = block->prev;
        } else {
            block->next->prev = block->prev;
        }

        // 'block' is now invalid / absorbed. Do not touch it further.
    }
}

// ============================================================================
// INTERNAL: validateBlock
// ============================================================================
// Paranoid consistency check. Call this whenever traversing the heap.
// Detects corruption, double-frees, and invalid pointers passed to kfree.
//
// Parameters:
//   block   - The block header to inspect.
//   context - Human-readable string indicating where the check originated.
// ============================================================================
static void validateBlock(KmallocBlock* block, const char* context) {
    // Check the magic sentinel. If this doesn't match, a buffer overflow
    // or use-after-free has corrupted the heap metadata.
    if (block->magic != KMALLOC_MAGIC) {
        printf("Heap corruption in %s at block 0x%x \n", context, block);
        __asm__ __volatile__("hlt");
    }

    // A block smaller than its own header is mathematically impossible
    // and indicates severe memory corruption.
    if (block->size < sizeof(KmallocBlock)) {
        printf("Invalid block size in %s \n", context);
        __asm__ __volatile__("hlt");
    }

    // Ensure the block address falls within the committed heap range.
    // This catches stray stack pointers or garbage addresses passed to kfree.
    uint32_t addr = (uint32_t)block;
    if (addr < heapStart || addr >= heapStart + heapSize) {
        printf("Block out of heap bounds in %s \n", context);
        __asm__ __volatile__("hlt");
    }
}

void changeHeapSize(uint32_t newSize)
{
    // Ensure boundaries are strictly page-aligned
    newSize = ALIGN_UP(newSize, 0x1000);
    
    uint32_t oldPages = heapSize / 0x1000; // Current number of committed pages 0 / 4096 = 0 meaning we have no pages committed yet

    uint32_t newPages = newSize / 0x1000; // Desired number of pages after expansion 64kb / 4096 = 16 pages are avaliable for allocation after expansion

    if (newPages > oldPages) {
        // --- PATH A: GROWING THE HEAP ---
        for (uint32_t i = oldPages; i < newPages; i++)
        {
            uint32_t phys = pmmAllocPageFrame(); // Get a new physical page frame from the PMM bitmap this give us the physical address of the new page frame we want to map into the heap

            uint32_t virt = heapStart + (i * 0x1000); // Calculate the virtual address for the new page frame based on the heap start and the page index if i=0 then the virtual address will just be the heap start if i=1 then the virtual address will be heap start + 4096 and so on

            memMapPage(virt, phys, PAGE_FLAG_WRITE); // Map the new physical page frame into the kernel page tables at the calculated virtual address with write permissions this updates the page tables so that accesses to 'virt' will now be translated to 'phys' and allows writing to that memory
        }
    } 
    else if (newPages < oldPages) {
        // --- PATH B: SHRINKING THE HEAP ---
        for (uint32_t i = oldPages; i > newPages; i--)
        {
            uint32_t virt = heapStart + ((i - 1) * 0x1000);
            
            // 1. Recover the physical frame from the active page table entry
            uint32_t pdIndex = virt >> 22;
            uint32_t ptIndex = (virt >> 12) & 0x3FF;
            uint32_t* pt = REC_PAGETABLE(pdIndex);
            
            uint32_t phys = pt[ptIndex] & ~0xFFF; // Strip the flags to get the raw address
            
            // 2. Free the frame back to your PMM bitmap
            // (Assumes you have a pmmFreePageFrame implementation matching your bitmap)
            pmmFreePageFrame(phys);
            
            // 3. Clear the translation entry and shoot down the translation lookaside buffer (TLB)
            pt[ptIndex] = 0;
            invalidate(virt);
        }
    }

    heapSize = newSize;
}