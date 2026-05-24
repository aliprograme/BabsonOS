#ifndef STDLIB_H
#define STDLIB_H

#include "stdint.h"

int atoi(const char *str);
void* malloc(uint32_t size);
void free(void* ptr);
void* realloc(void* ptr, uint32_t size);

#endif