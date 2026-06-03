#include "framebuffer.h"
#include "memory.h"
#include "stdio.h"
#include "multiboot.h"
#include "font8x16.h"

#define FB_VIRT_BASE 0xE0000000

static framebuffer_t fb;
static int cursor_x = 0;
static int cursor_y = 0;
static bool initialized = false;

bool fb_is_initialized(void)
{
    return initialized;
}

framebuffer_t* fb_get(void)
{
    return &fb;
}

void fb_init(struct multiboot_info *bootInfo)
{
    fb.phys_addr =
        ((uint64_t)bootInfo->framebuffer_addr_high << 32) |
        bootInfo->framebuffer_addr_low;

    fb.width  = bootInfo->framebuffer_width;
    fb.height = bootInfo->framebuffer_height;
    fb.pitch  = bootInfo->framebuffer_pitch;
    fb.bpp    = bootInfo->framebuffer_bpp;

    fb.virt_addr = FB_VIRT_BASE;

    fb.size = fb.pitch * fb.height;
    fb.size = (fb.size + 0xFFF) & ~0xFFF;

    printf("[FB] phys=0x%x size=%u\n", fb.phys_addr, fb.size);
    initialized = true;
}

void fb_map(void)
{
    uint32_t phys = fb.phys_addr;

    for (uint32_t offset = 0; offset < fb.size; offset += 0x1000)
    {
        memMapPage(
            fb.virt_addr + offset,
            phys + offset,
            PAGE_FLAG_PRESENT | PAGE_FLAG_WRITE
        );
    }

    printf("[FB] framebuffer mapped at 0x%x\n", fb.virt_addr);
}

void fb_putpixel(int x, int y, uint32_t color)
{
    if (x < 0 || y < 0 || x >= (int)fb.width || y >= (int)fb.height)
        return;

    uint32_t *fb_ptr = (uint32_t*)fb.virt_addr;
    uint32_t index = (fb.pitch / 4) * y + x;
    fb_ptr[index] = color;
}

void fb_putc(int x, int y, char c, uint32_t color)
{
    const uint8_t *glyph = font8x16[(unsigned char)c];

    for (int i = 0; i < 16; i++)
    {
        uint8_t row = glyph[i];
        for (int j = 0; j < 8; j++)
        {
            if (row & (0x80 >> j))
            {
                fb_putpixel(x + j, y + i, color);
            }
        }
    }
}

void fb_fill(uint32_t color)
{
    uint32_t *fb_ptr = (uint32_t*)fb.virt_addr;
    uint32_t pixels = (fb.pitch / 4) * fb.height;

    for (uint32_t i = 0; i < pixels; i++)
        fb_ptr[i] = color;
}

void fb_scroll(int lines, uint32_t bg_color)
{
    if (lines <= 0) return;
    if (lines >= (int)fb.height / 16) {
        fb_fill(bg_color);
        return;
    }

    uint32_t *fb_ptr = (uint32_t*)fb.virt_addr;
    uint32_t line_height = 16; // FONT_HEIGHT
    uint32_t pixels_to_scroll = (fb.height - lines * line_height) * (fb.pitch / 4);
    uint32_t offset = (lines * line_height) * (fb.pitch / 4);

    // Use a custom fast memcpy/memmove or just loop if you don't have one
    // But since it's a higher-half kernel, we should have a libc-style memcpy
    extern void* memcpy(void* dest, const void* src, size_t n);
    memcpy(fb_ptr, fb_ptr + offset, pixels_to_scroll * 4);

    // Clear the newly exposed area at the bottom
    uint32_t total_pixels = (fb.pitch / 4) * fb.height;
    for (uint32_t i = pixels_to_scroll; i < total_pixels; i++) {
        fb_ptr[i] = bg_color;
    }
}

void fb_puts(const char *str, uint32_t color)
{
    while (*str)
    {
        if (*str == '\n')
        {
            cursor_x = 0;
            cursor_y += 16;
        }
        else
        {
            fb_putc(cursor_x, cursor_y, *str, color);
            cursor_x += 8;
            if (cursor_x + 8 >= (int)fb.width)
            {
                cursor_x = 0;
                cursor_y += 16;
            }
        }
        str++;
    }
}
