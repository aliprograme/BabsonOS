#include "stdio.h"
#include "stdlib.h"

const char interp[] __attribute__((section(".interp"))) = "/tarfs/ld-babson.so";

int main(int argc, char **argv) {
    printf("Hello from a DYNAMIC executable!\n");
    printf("Argc: %d\n", argc);
    for (int i = 0; i < argc; i++) {
        printf("argv[%d]: %s\n", i, argv[i]);
    }
    return 0;
}
