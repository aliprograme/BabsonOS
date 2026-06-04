#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H

#include "stdint.h"
struct multiboot_info;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;

    uint32_t phys_addr;   // physical framebuffer
    uint32_t virt_addr;   // mapped virtual framebuffer

    uint32_t size;
} framebuffer_t;

void fb_init(struct multiboot_info *bootInfo);
bool fb_is_initialized(void);
void fb_map(void);

void fb_putpixel(int x, int y, uint32_t color);
void fb_putc(int x, int y, char c, uint32_t color);
void fb_puts(const char *str, uint32_t color);
void fb_fill(uint32_t color);
void fb_scroll(int lines, uint32_t bg_color);
uint32_t fb_get_width(void);
uint32_t fb_get_height(void);

framebuffer_t* fb_get(void);

#endif
