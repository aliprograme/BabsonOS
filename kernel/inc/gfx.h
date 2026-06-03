#ifndef GFX_H
#define GFX_H

#include "stdint.h"

// Basic Color definitions (0xAARRGGBB)
#define GFX_COLOR_BLACK   0xFF000000
#define GFX_COLOR_WHITE   0xFFFFFFFF
#define GFX_COLOR_RED     0xFFFF0000
#define GFX_COLOR_GREEN   0xFF00FF00
#define GFX_COLOR_BLUE    0xFF0000FF
#define GFX_COLOR_GREY    0xFFAAAAAA
#define GFX_COLOR_DARK_GREY 0xFF555555

typedef uint32_t color_t;

// Drawing primitives
void gfx_draw_pixel(int x, int y, color_t color);
void gfx_draw_line(int x0, int y0, int x1, int y1, color_t color);
void gfx_draw_rect(int x, int y, int w, int h, color_t color);
void gfx_draw_rect_filled(int x, int y, int w, int h, color_t color);
void gfx_draw_rect_rounded(int x, int y, int w, int h, int r, color_t color);
void gfx_draw_gradient_vertical(int x, int y, int w, int h, color_t color1, color_t color2);
void gfx_draw_circle(int x0, int y0, int radius, color_t color);
void gfx_draw_circle_filled(int x0, int y0, int radius, color_t color);
void gfx_draw_text(int x, int y, const char* str, color_t color);

// UI helpers
void gfx_draw_window_border(int x, int y, int w, int h, const char* title, color_t bg_color);

// Image loading (BMP)
int gfx_draw_bmp(const char* filename, int x, int y);

#endif
