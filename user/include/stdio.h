
/*
 * BabsonOS Userland printf Implementation
 * 
 * Supports format specifiers:
 *   %%  - literal percent sign
 *   %c  - character
 *   %s  - string
 *   %d  - signed decimal integer
 *   %i  - signed decimal integer (same as %d)
 *   %u  - unsigned decimal integer
 *   %x  - unsigned hexadecimal (lowercase)
 *   %X  - unsigned hexadecimal (uppercase)
 *   %p  - pointer (hexadecimal)
 *   %o  - unsigned octal
 *   %b  - unsigned binary (non-standard extension)
 * 
 * Flags:
 *   -   left-align
 *   +   always show sign for signed numbers
 *   ' ' (space) show space for positive signed numbers
 *   0   zero-pad
 *   #   alternate form (0x for hex, 0 for octal)
 * 
 * Width and precision supported.
 * No floating point support.
 */

#ifndef _STDIO_H
#define _STDIO_H

#include "stdint.h"
#include "stddef.h"
#include "syscall.h"
#include "string.h"
#include "stdarg.h"

/* Standard file descriptors */
#define STDIN_FILENO    0
#define STDOUT_FILENO   1
#define STDERR_FILENO   2

/* EOF indicator */
#define EOF (-1)

/* Standard I/O functions */
void putc(char c);
void puts(const char *str);
int  printf(const char *format, ...);
int  sprintf(char *str, const char *format, ...);
int  snprintf(char *str, uint32_t size, const char *format, ...);
int  fprintf(int fd, const char *format, ...);
int  vprintf(const char *format, va_list args);
int  vsprintf(char *str, const char *format, va_list args);
int  vsnprintf(char *str, uint32_t size, const char *format, va_list args);

/* File I/O stubs (minimal implementation) */
int  putchar(int c);
int  getchar(void);

#endif
