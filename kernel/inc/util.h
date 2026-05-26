#ifndef UTIL_H
#define UTIL_H

#include "stdint.h"

struct InterruptRegisters
{
    uint32_t ds, es, fs, gs;                          // Saved Segment Registers
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax; // Pushed by pusha
    uint32_t int_no, err_code;                       // Pushed by Macro
    uint32_t eip, cs, eflags, useresp, ss;           // Pushed by CPU
};

#define NULL ((void *)0)

void *memcpy(void *dest, const void *src, uint32_t count);
void *memset(void *dest, char val, uint32_t count);
void outPortB(uint16_t Port, uint8_t Value);
char inPortB(uint16_t port);
int atoi(const char *str);
uint32_t strlen(const char *s);
int strcmp(const char *a, const char *b);
char *strcpy(char *dest, const char *src);
char *strchr(const char *s, int c);
#define CEIL_DIV(a, b) (((a + b) - 1) / b)

#endif
