#include "gfx.h"
#include "framebuffer.h"
#include "util.h"
#include "tarfs.h"
#include "kmalloc.h"
#include "stdio.h"

#define ABS(x) ((x) < 0 ? -(x) : (x))
#define ALIGN_UP_GFX(val, align) (((val) + (align) - 1) & ~((align) - 1))

// Pixel drawing wrapper
void gfx_draw_pixel(int x, int y, color_t color) {
    fb_putpixel(x, y, color);
}

// Bresenham's line algorithm
void gfx_draw_line(int x0, int y0, int x1, int y1, color_t color) {
    // Fast horizontal line
    if (y0 == y1) {
        int start = x0 < x1 ? x0 : x1;
        int end = x0 < x1 ? x1 : x0;
        for (int i = start; i <= end; i++) fb_putpixel(i, y0, color);
        return;
    }
    // Fast vertical line
    if (x0 == x1) {
        int start = y0 < y1 ? y0 : y1;
        int end = y0 < y1 ? y1 : y0;
        for (int i = start; i <= end; i++) fb_putpixel(x0, i, color);
        return;
    }

    int dx = ABS(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -ABS(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;

    for (;;) {
        gfx_draw_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

// Rectangle (outline)
void gfx_draw_rect(int x, int y, int w, int h, color_t color) {
    gfx_draw_line(x, y, x + w - 1, y, color);
    gfx_draw_line(x, y + h - 1, x + w - 1, y + h - 1, color);
    gfx_draw_line(x, y, x, y + h - 1, color);
    gfx_draw_line(x + w - 1, y, x + w - 1, y + h - 1, color);
}

// Rectangle (filled)
void gfx_draw_rect_filled(int x, int y, int w, int h, color_t color) {
    for (int j = y; j < y + h; j++) {
        gfx_draw_line(x, j, x + w - 1, j, color);
    }
}

// Rounded Rectangle (filled)
void gfx_draw_rect_rounded(int x, int y, int w, int h, int r, color_t color) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    // Center rectangle
    gfx_draw_rect_filled(x + r, y, w - 2 * r, h, color);
    // Left side rectangle
    gfx_draw_rect_filled(x, y + r, r, h - 2 * r, color);
    // Right side rectangle
    gfx_draw_rect_filled(x + w - r, y + r, r, h - 2 * r, color);

    // Corners using midpoint circle logic variants
    int cx, cy;
    // Top-left
    cx = x + r; cy = y + r;
    for (int i = 0; i <= r; i++) {
        for (int j = 0; j <= r; j++) {
            if (i*i + j*j <= r*r) gfx_draw_pixel(cx - i, cy - j, color);
        }
    }
    // Top-right
    cx = x + w - r - 1; cy = y + r;
    for (int i = 0; i <= r; i++) {
        for (int j = 0; j <= r; j++) {
            if (i*i + j*j <= r*r) gfx_draw_pixel(cx + i, cy - j, color);
        }
    }
    // Bottom-left
    cx = x + r; cy = y + h - r - 1;
    for (int i = 0; i <= r; i++) {
        for (int j = 0; j <= r; j++) {
            if (i*i + j*j <= r*r) gfx_draw_pixel(cx - i, cy + j, color);
        }
    }
    // Bottom-right
    cx = x + w - r - 1; cy = y + h - r - 1;
    for (int i = 0; i <= r; i++) {
        for (int j = 0; j <= r; j++) {
            if (i*i + j*j <= r*r) gfx_draw_pixel(cx + i, cy + j, color);
        }
    }
}

// Vertical Gradient
void gfx_draw_gradient_vertical(int x, int y, int w, int h, color_t color1, color_t color2) {
    uint8_t a1 = (color1 >> 24) & 0xFF, r1 = (color1 >> 16) & 0xFF, g1 = (color1 >> 8) & 0xFF, b1 = color1 & 0xFF;
    uint8_t a2 = (color2 >> 24) & 0xFF, r2 = (color2 >> 16) & 0xFF, g2 = (color2 >> 8) & 0xFF, b2 = color2 & 0xFF;

    for (int j = 0; j < h; j++) {
        uint8_t a = a1 + (a2 - a1) * j / h;
        uint8_t r = r1 + (r2 - r1) * j / h;
        uint8_t g = g1 + (g2 - g1) * j / h;
        uint8_t b = b1 + (b2 - b1) * j / h;
        color_t color = (a << 24) | (r << 16) | (g << 8) | b;
        gfx_draw_line(x, y + j, x + w - 1, y + j, color);
    }
}

// Midpoint circle algorithm
void gfx_draw_circle(int x0, int y0, int radius, color_t color) {
    int x = radius;
    int y = 0;
    int err = 0;

    while (x >= y) {
        gfx_draw_pixel(x0 + x, y0 + y, color);
        gfx_draw_pixel(x0 + y, y0 + x, color);
        gfx_draw_pixel(x0 - y, y0 + x, color);
        gfx_draw_pixel(x0 - x, y0 + y, color);
        gfx_draw_pixel(x0 - x, y0 - y, color);
        gfx_draw_pixel(x0 - y, y0 - x, color);
        gfx_draw_pixel(x0 + y, y0 - x, color);
        gfx_draw_pixel(x0 + x, y0 - y, color);

        if (err <= 0) {
            y += 1;
            err += 2 * y + 1;
        }
        if (err > 0) {
            x -= 1;
            err -= 2 * x + 1;
        }
    }
}

// Filled circle
void gfx_draw_circle_filled(int x0, int y0, int radius, color_t color) {
    int x = radius;
    int y = 0;
    int err = 0;

    while (x >= y) {
        gfx_draw_line(x0 - x, y0 + y, x0 + x, y0 + y, color);
        gfx_draw_line(x0 - y, y0 + x, x0 + y, y0 + x, color);
        gfx_draw_line(x0 - x, y0 - y, x0 + x, y0 - y, color);
        gfx_draw_line(x0 - y, y0 - x, x0 + y, y0 - x, color);

        if (err <= 0) {
            y += 1;
            err += 2 * y + 1;
        }
        if (err > 0) {
            x -= 1;
            err -= 2 * x + 1;
        }
    }
}

void gfx_draw_text(int x, int y, const char* str, color_t color) {
    if (!str) return;
    int cur_x = x;
    while (*str) {
        fb_putc(cur_x, y, *str++, color);
        cur_x += 8; // 8x16 font assumed based on common OS habits
    }
}

// UI helper: A basic classic window frame
void gfx_draw_window_border(int x, int y, int w, int h, const char* title, color_t bg_color) {
    // Background
    gfx_draw_rect_filled(x, y, w, h, bg_color);
    
    // Outer border (beveled look)
    gfx_draw_line(x, y, x + w - 1, y, GFX_COLOR_WHITE); // Top highlight
    gfx_draw_line(x, y, x, y + h - 1, GFX_COLOR_WHITE); // Left highlight
    gfx_draw_line(x + w - 1, y, x + w - 1, y + h - 1, GFX_COLOR_BLACK); // Right shadow
    gfx_draw_line(x, y + h - 1, x + w - 1, y + h - 1, GFX_COLOR_BLACK); // Bottom shadow

    // Title bar
    int title_h = 20;
    gfx_draw_rect_filled(x + 2, y + 2, w - 4, title_h, 0xFF0000AA); // Dark blue title bar
    
    if (title) {
        // We'd need a string drawing function that doesn't use the console cursor
        // For now, let's assume fb_putc could be used with specific coordinates
        int tx = x + 5;
        int ty = y + 2;
        while (*title) {
            fb_putc(tx, ty, *title++, GFX_COLOR_WHITE);
            tx += 8;
        }
    }
}

// BMP Structure
#pragma pack(push, 1)
typedef struct {
    uint16_t type;
    uint32_t size;
    uint16_t reserved1;
    uint16_t reserved2;
    uint32_t offset;
} bmp_header_t;

typedef struct {
    uint32_t size;
    int32_t  width;
    int32_t  height;
    uint16_t planes;
    uint16_t bpp;
    uint32_t compression;
    uint32_t image_size;
    int32_t  x_ppm;
    int32_t  y_ppm;
    uint32_t colors_used;
    uint32_t colors_important;
} bmp_info_header_t;
#pragma pack(pop)

int gfx_draw_bmp(const char* filename, int x, int y) {
    uint32_t size = 0;
    char* data = tarfs_cat(filename, &size);
    if (!data) return -1;

    bmp_header_t* header = (bmp_header_t*)data;
    if (header->type != 0x4D42) return -2; // Not a BMP

    bmp_info_header_t* info = (bmp_info_header_t*)(data + sizeof(bmp_header_t));
    
    // Only support 24 or 32 bpp for simplicity
    if (info->bpp != 24 && info->bpp != 32) return -3;

    uint8_t* pixels = (uint8_t*)(data + header->offset);
    int width = info->width;
    int height = info->height;
    bool flip = true;

    if (height < 0) {
        height = -height;
        flip = false;
    }

    for (int i = 0; i < height; i++) {
        for (int j = 0; j < width; j++) {
            int py = flip ? (height - 1 - i) : i;
            uint8_t* p = pixels + (i * ALIGN_UP_GFX(width * (info->bpp / 8), 4)) + (j * (info->bpp / 8));
            
            color_t color;
            if (info->bpp == 24) {
                color = (0xFF << 24) | (p[2] << 16) | (p[1] << 8) | p[0];
            } else {
                color = (p[3] << 24) | (p[2] << 16) | (p[1] << 8) | p[0];
            }
            
            gfx_draw_pixel(x + j, y + py, color);
        }
    }

    return 0;
}
