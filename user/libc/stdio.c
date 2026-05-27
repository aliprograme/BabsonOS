#include "stdio.h"
#include "syscall.h"
#include "string.h"

void putc(char c)
{
    sys_write(1, &c, 1);
}

void printf(const char* str)
{
    if (!str) return;
    sys_write(1, str, strlen(str));
}

void puts(const char* str)
{
    if (!str) return;
    sys_write(1, str, strlen(str));
    putc('\n');
}

