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
uint16_t inPortW(uint16_t port);        /* NEW */
void outPortW(uint16_t port, uint16_t value);  /* NEW */
void outPortD(uint16_t port, uint32_t value);
uint32_t inPortD(uint16_t port);
int atoi(const char *str);
uint32_t strlen(const char *s);
int strcmp(const char *a, const char *b);
char *strcpy(char *dest, const char *src);
char *strncpy(char *dest, const char *src, size_t n);  /* NEW */
char *strtok(char *str, const char *delim);              /* NEW */
char *strchr(const char *s, int c);
char *strcat(char *dest, const char *src);
char *strrchr(const char *s, int c);
#define CEIL_DIV(a, b) (((a) + (b) - 1) / (b));
#define FLOOR_DIV(a, b) ((a) / (b));

#endif