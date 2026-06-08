#ifndef STDLIB_H
#define STDLIB_H

#include "stdint.h"
#include "stddef.h"

int atoi(const char *str);
void* malloc(uint32_t size);
void free(void* ptr);
void* realloc(void* ptr, uint32_t size);
void* calloc(uint32_t nmemb, uint32_t size);

// Convert integer to string.
// buf    — output buffer (caller must provide at least 12 bytes for int32)
// base   — 10 for decimal, 16 for hex, 2 for binary
// Returns buf so calls can be chained: sys_print(itoa(n, buf, 10))
char *itoa(int value, char *buf, int base);

// Unsigned variant — use this for uint32_t values to avoid sign issues
// (e.g. printing IP address octets, memory addresses, large counters)
char *utoa(unsigned int value, char *buf, int base);

#endif