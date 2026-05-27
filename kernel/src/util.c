#include "util.h"

void *memcpy(void *dest, const void *src, uint32_t count)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;

    for (uint32_t i = 0; i < count; i++)
        d[i] = s[i];

    return dest;
}

void *memset(void *dest, char val, uint32_t count)
{
    uint8_t *d = (uint8_t *)dest;

    for (uint32_t i = 0; i < count; i++)
        d[i] = val;

    return dest;
}

void outPortB(uint16_t Port, uint8_t Value)
{
    asm volatile("outb %1, %0" : : "dN"(Port), "a"(Value));
}

char inPortB(uint16_t port)
{
    char rv;
    asm volatile("inb %1, %0" : "=a"(rv) : "dN"(port));
    return rv;
}

// The Missing Piece: Read a stream of 16-bit words from an I/O port into memory
void inPortw(uint16_t port, void *addr, uint32_t count) {
    __asm__ volatile("rep insw" 
                     : "+D"(addr), "+c"(count) 
                     : "d"(port) 
                     : "memory");
}

int atoi(const char *str)
{
    int res = 0;
    int i = 0;
    while (str[i] == ' ')
        i++; // Skip leading spaces
    for (; str[i] != '\0'; ++i)
    {
        if (str[i] < '0' || str[i] > '9')
            break;
        res = res * 10 + str[i] - '0';
    }
    return res;
}

uint32_t strlen(const char *s)
{
    uint32_t len = 0;
    while (*s++)
        len++;
    return len;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (*a != *b)
            return (uint8_t)*a - (uint8_t)*b;
        a++;
        b++;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

char *strcpy(char *dest, const char *src)
{
    char *d = dest;
    while ((*d++ = *src++))
        ;
    return dest;
}

char *strchr(const char *s, int c)
{
    while (*s != (char)c)
    {
        if (!*s)
            return NULL;
        s++;
    }
    return (char *)s;
}