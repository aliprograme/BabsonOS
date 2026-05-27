#ifndef FAT16_H
#define FAT16_H
#include "stdint.h"

int init_fat16(void);
int fat16_load_file(const char *filename, uint8_t *dest_buffer);

#endif