#include "util.h"

void* memcpy(void* dest, const void* src, uint32_t count)
{
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;

    for (uint32_t i = 0; i < count; i++)
        d[i] = s[i];

    return dest;
}

void* memset(void* dest, char val, uint32_t count)
{
    uint8_t* d = (uint8_t*)dest;

    for (uint32_t i = 0; i < count; i++)
        d[i] = val;

    return dest;
}

void outPortB(uint16_t Port, uint8_t Value){
    asm volatile ("outb %1, %0" : : "dN" (Port), "a" (Value));
}

char inPortB(uint16_t port){
    char rv;
    asm volatile("inb %1, %0": "=a"(rv):"dN"(port));
    return rv;
}