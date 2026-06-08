#include "string.h"
#include "stdlib.h"
#include "stdint.h"

int strcmp(const char *s1, const char *s2)
{
    while (*s1 && (*s1 == *s2))
    {
        s1++;
        s2++;
    }
    return *(unsigned char *)s1 - *(unsigned char *)s2;
}

int strncmp(const char *s1, const char *s2, int n)
{
    while (n > 0 && *s1 && (*s1 == *s2))
    {
        s1++;
        s2++;
        n--;
    }

    if (n == 0)
        return 0;

    return *(unsigned char *)s1 - *(unsigned char *)s2;
}

int strlen(const char *s)
{
    int len = 0;
    while (s[len])
        len++;
    return len;
}

char *strcpy(char *dest, const char *src)
{
    char *d = dest;
    while ((*d++ = *src++));
    return dest;
}

char *strcat(char *dest, const char *src)
{
    char *d = dest;
    while (*d) d++;
    while ((*d++ = *src++));
    return dest;
}

char *strchr(const char *s, int c)
{
    while (*s != (char)c)
    {
        if (!*s++)
            return 0;
    }
    return (char *)s;
}

char *strstr(const char *haystack, const char *needle)
{
    if (!*needle)
        return (char *)haystack;
    for (; *haystack; haystack++)
    {
        if (*haystack == *needle)
        {
            const char *h = haystack;
            const char *n = needle;
            while (*h && *n && *h == *n)
            {
                h++;
                n++;
            }
            if (!*n)
                return (char *)haystack;
        }
    }
    return ((void*)0);
}

void *memset(void *dest, int value, uint32_t size)
{
    uint8_t *d = (uint8_t *)dest;

    for (uint32_t i = 0; i < size; i++)
        d[i] = (uint8_t)value;

    return dest;
}

void *memcpy(void *dest, const void *src, uint32_t size)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    for (uint32_t i = 0; i < size; i++)
        d[i] = s[i];
    return dest;
}

void *memmove(void *dest, const void *src, uint32_t size)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        for (uint32_t i = 0; i < size; i++)
            d[i] = s[i];
    } else if (d > s) {
        for (uint32_t i = size; i > 0; i--)
            d[i-1] = s[i-1];
    }
    return dest;
}

int memcmp(const void *a, const void *b, uint32_t size)

{
    const uint8_t *x = (const uint8_t *)a;
    const uint8_t *y = (const uint8_t *)b;

    for (uint32_t i = 0; i < size; i++)
    {
        if (x[i] != y[i])
            return x[i] - y[i];
    }

    return 0;
}

char *strrchr(const char *s, int c)
{
    const char *last = 0;

    while (*s)
    {
        if (*s == (char)c)
            last = s;
        s++;
    }

    if ((char)c == '\0')
        return (char *)s;

    return (char *)last;
}

char *strncpy(char *dest, const char *src, int n)
{
    int i;

    for (i = 0; i < n && src[i]; i++)
        dest[i] = src[i];

    for (; i < n; i++)
        dest[i] = '\0';

    return dest;
}

static char tolower_ascii(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');

    return c;
}

int strncasecmp(const char *s1, const char *s2, int n)
{
    while (n > 0)
    {
        char c1 = tolower_ascii(*s1);
        char c2 = tolower_ascii(*s2);

        if (c1 != c2)
            return (unsigned char)c1 - (unsigned char)c2;

        if (c1 == '\0')
            return 0;

        s1++;
        s2++;
        n--;
    }

    return 0;
}