#ifndef STRING_H
#define STRING_H

#include "stdint.h"

int strcmp(const char *s1, const char *s2);
int strncmp(const char *s1, const char *s2, int n);
int strlen(const char *s);
char *strcpy(char *dest, const char *src);
char *strcat(char *dest, const char *src);
char *strchr(const char *s, int c);
char *strstr(const char *haystack, const char *needle);
char *strrchr(const char *s, int c);
char *strncpy(char *dest, const char *src, int n);
int strncasecmp(const char *s1, const char *s2, int n);
void *memset(void *dest, int value, uint32_t size);
void *memcpy(void *dest, const void *src, uint32_t size);
void *memmove(void *dest, const void *src, uint32_t size);
int memcmp(const void *a, const void *b, uint32_t size);

#endif
