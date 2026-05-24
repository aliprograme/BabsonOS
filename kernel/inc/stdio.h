#ifndef STDIO_H
#define STDIO_H
#include "stdint.h"

void putc(char c);
void puts(const char* str);
void printf(const char* fmt, ...);

// Helper for number formatting
int* printf_number(int* argp, int length, bool sign, int radix, bool upper);

// Assembly bridge
extern void x86_div64_32(uint64_t dividend, uint32_t divisor, uint64_t* quotient, uint32_t* remainder);

#define PRINTF_STATE_START  0
#define PRINTF_STATE_LENGTH 1
#define PRINTF_STATE_SHORT  2
#define PRINTF_STATE_LONG   3
#define PRINTF_STATE_SPEC   4

#define PRINTF_LENGTH_START      0
#define PRINTF_LENGTH_SHORT_SHORT 1
#define PRINTF_LENGTH_SHORT       2
#define PRINTF_LENGTH_LONG        3
#define PRINTF_LENGTH_LONG_LONG   4

#endif