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

uint16_t inPortW(uint16_t port) {
    uint16_t result;
    __asm__ __volatile__("inw %1, %0" : "=a"(result) : "Nd"(port));
    return result;
}

void outPortW(uint16_t port, uint16_t value) {
    __asm__ __volatile__("outw %0, %1" : : "a"(value), "Nd"(port));
}

void outPortD(uint16_t port, uint32_t value) {
    __asm__ __volatile__("outl %0, %1" : : "a"(value), "Nd"(port));
}

uint32_t inPortD(uint16_t port) {
    uint32_t result;
    __asm__ __volatile__("inl %1, %0" : "=a"(result) : "Nd"(port));
    return result;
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

char *strncpy(char *dest, const char *src, size_t n)
{
    size_t i;

    for (i = 0; i < n && src[i]; i++)
        dest[i] = src[i];

    for (; i < n; i++)
        dest[i] = '\0';

    return dest;
}

char *strtok(char *str, const char *delim)
{
    static char *next;

    if (str)
        next = str;

    if (!next)
        return NULL;

    while (*next && strchr(delim, *next))
        next++;

    if (!*next)
        return NULL;

    char *start = next;

    while (*next && !strchr(delim, *next))
        next++;

    if (*next) {
        *next = '\0';
        next++;
    }

    return start;
}

char *strcat(char *dest, const char *src)
{
    char *d = dest;
    while (*d) d++;
    while ((*d++ = *src++));
    return dest;
}

char *strrchr(const char *s, int c)
{
    const char *last = NULL;
    
    while (*s) {
        if (*s == (char)c) {
            last = s; // Keep tracking the most recent match found
        }
        s++;
    }
    
    // Handle the null-terminator edge case if searching for '\0'
    if ((char)c == '\0') {
        return (char *)s;
    }
    
    return (char *)last;
}