#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "syscall.h"

int main(int argc, char **argv) {
    printf("Starting Malloc Test...\n");

    // Test 1: Basic malloc/free
    char *ptr1 = (char*)malloc(100);
    if (ptr1) {
        printf("Allocated ptr1 at 0x%x\n", (uint32_t)ptr1);
        strcpy(ptr1, "Hello, Malloc!");
        printf("ptr1 content: %s\n", ptr1);
        free(ptr1);
        printf("Freed ptr1\n");
    } else {
        printf("Failed to allocate ptr1\n");
    }

    // Test 2: Multiple allocations
    void *p1 = malloc(64);
    void *p2 = malloc(128);
    void *p3 = malloc(256);

    printf("p1: 0x%x, p2: 0x%x, p3: 0x%x\n", (uint32_t)p1, (uint32_t)p2, (uint32_t)p3);

    free(p2);
    printf("Freed p2\n");

    void *p4 = malloc(100);
    printf("p4 (should reuse p2 or be new): 0x%x\n", (uint32_t)p4);

    free(p1);
    free(p3);
    free(p4);

    // Test 3: Realloc
    char *rptr = (char*)malloc(10);
    strcpy(rptr, "12345678");
    printf("rptr: %s\n", rptr);

    rptr = (char*)realloc(rptr, 100);
    strcat(rptr, " - now it's much longer than it was before!");
    printf("rptr after realloc: %s\n", rptr);
    free(rptr);

    // Test 4: Calloc
    int *cptr = (int*)calloc(10, sizeof(int));
    int zero_check = 1;
    for (int i = 0; i < 10; i++) {
        if (cptr[i] != 0) zero_check = 0;
    }
    printf("calloc zero check: %s\n", zero_check ? "PASSED" : "FAILED");
    free(cptr);

    printf("Malloc Test Complete!\n");
    return 0;
}
