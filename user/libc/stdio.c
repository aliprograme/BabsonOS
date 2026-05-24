#include "stdio.h"
#include "syscall.h"

void printf(const char* str)
{
    sys_print(str);
}

void puts(const char* str)
{
    sys_print(str);
    sys_print("\n");
}