#ifndef UTIL_H
#define UTIL_H

#include "stdint.h"

struct InterruptRegisters
{
    uint32_t ds, es, fs, gs;
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags, useresp, ss;
};

#define NULL ((void *)0)

void *memcpy(void *dest, const void *src, uint32_t count);
void *memset(void *dest, char val, uint32_t count);
int memcmp(const void *s1, const void *s2, uint32_t n);
void outPortB(uint16_t Port, uint8_t Value);
char inPortB(uint16_t port);
void inPortw(uint16_t port, void *addr, uint32_t count);
// uint16_t inPortW(uint16_t port);        /* NEW */
// void outPortW(uint16_t port, uint16_t value);  /* NEW */
int atoi(const char *str);
uint32_t strlen(const char *s);
int strcmp(const char *a, const char *b);
char *strcpy(char *dest, const char *src);
// char *strncpy(char *dest, const char *src, uint32_t n);  /* NEW */
// char *strtok(char *str, const char *delim);              /* NEW */
char *strchr(const char *s, int c);
#define CEIL_DIV(a, b) (((a + b) - 1) / b)

#endif