/*
 * gfx_extended.h  –  BabsonOS Extended Graphics Library
 *
 * Drop-in replacement / extension for the original gfx.h.
 * Add the new SYS_GFX_* numbers to syscall_numbers.h and wire them up
 * in syscall.c (see syscall_extended.c for the handler additions).
 */

#ifndef GFX_EXTENDED_H
#define GFX_EXTENDED_H

#include "stdint.h"

/* ------------------------------------------------------------------ */
/*  Colour helpers                                                      */
/* ------------------------------------------------------------------ */
typedef unsigned int color_t;

#define RGBA(r,g,b,a) (((a)<<24)|((r)<<16)|((g)<<8)|(b))
#define RGB(r,g,b)    RGBA(r,g,b,0xFF)

/* Palette */
#define GFX_BLACK         RGB(0,0,0)
#define GFX_WHITE         RGB(255,255,255)
#define GFX_RED           RGB(220,50,50)
#define GFX_GREEN         RGB(50,200,80)
#define GFX_BLUE          RGB(74,144,226)
#define GFX_DARK_BLUE     RGB(30,60,120)
#define GFX_CYAN          RGB(0,200,220)
#define GFX_YELLOW        RGB(255,220,50)
#define GFX_ORANGE        RGB(255,140,0)
#define GFX_PURPLE        RGB(128,0,200)
#define GFX_PINK          RGB(255,100,180)
#define GFX_GREY          RGB(100,100,100)
#define GFX_LIGHT_GREY    RGB(200,200,200)
#define GFX_DARK_GREY     RGB(40,40,40)
#define GFX_TRANSPARENT   0x00000000

/* Compatibility aliases (kernel gfx.c uses GFX_COLOR_* variants) */
#define GFX_COLOR_BLACK     GFX_BLACK
#define GFX_COLOR_WHITE     GFX_WHITE
#define GFX_COLOR_RED       GFX_RED
#define GFX_COLOR_GREEN     GFX_GREEN
#define GFX_COLOR_BLUE      GFX_BLUE
#define GFX_COLOR_GREY      GFX_GREY
#define GFX_COLOR_DARK_GREY GFX_DARK_GREY

/* Desktop palette */
#define COLOR_WALLPAPER_TOP    RGB(20,30,60)
#define COLOR_WALLPAPER_BOTTOM RGB(80,40,120)
#define COLOR_TASKBAR_TOP      RGB(20,20,30)
#define COLOR_TASKBAR_BOTTOM   RGB(10,10,20)
#define COLOR_WIN_TITLE_L      RGB(60,120,220)
#define COLOR_WIN_TITLE_R      RGB(30,70,150)
#define COLOR_WIN_BODY         RGB(245,245,248)
#define COLOR_WIN_SHADOW       RGBA(0,0,0,100)
#define COLOR_ICON_BG          RGBA(255,255,255,30)
#define COLOR_ACCENT           RGB(74,144,226)
#define COLOR_CLOSE_BTN        RGB(255,80,80)
#define COLOR_MIN_BTN          RGB(255,190,0)
#define COLOR_MAX_BTN          RGB(50,200,80)
#define COLOR_TERMINAL_BG      RGB(12,12,18)
#define COLOR_TERMINAL_TEXT    RGB(0,220,100)
#define COLOR_STATUS_OK        RGB(50,200,80)
#define COLOR_STATUS_WARN      RGB(255,190,0)
#define COLOR_STATUS_ERR       RGB(255,80,80)

/* ------------------------------------------------------------------ */
/*  New syscall numbers  (add to syscall_numbers.h)                    */
/* ------------------------------------------------------------------ */
#define SYS_GFX_TRIANGLE        68
#define SYS_GFX_ELLIPSE         69
#define SYS_GFX_ARC             70
#define SYS_GFX_POLYGON         71
#define SYS_GFX_SHADOW_RECT     72
#define SYS_GFX_BLEND_PIXEL     73
#define SYS_GFX_FILL_SCREEN     74
#define SYS_GFX_HLINE           75
#define SYS_GFX_VLINE           76

/* ------------------------------------------------------------------ */
/*  Kernel-side function prototypes  (add to gfx.h / gfx.c)           */
/* ------------------------------------------------------------------ */

/* Already existing – kept for reference */
void gfx_draw_pixel(int x, int y, color_t color);
void gfx_draw_line(int x0, int y0, int x1, int y1, color_t color);
void gfx_draw_rect(int x, int y, int w, int h, color_t color);
void gfx_draw_rect_filled(int x, int y, int w, int h, color_t color);
void gfx_draw_rect_rounded(int x, int y, int w, int h, int r, color_t color);
void gfx_draw_gradient_vertical(int x, int y, int w, int h,
                                 color_t c1, color_t c2);
void gfx_draw_circle(int x0, int y0, int radius, color_t color);
void gfx_draw_circle_filled(int x0, int y0, int radius, color_t color);
void gfx_draw_text(int x, int y, const char *str, color_t color);
int  gfx_draw_bmp(const char *filename, int x, int y);

/* New kernel primitives */
void gfx_draw_triangle_filled(int x0, int y0,
                               int x1, int y1,
                               int x2, int y2, color_t color);
void gfx_draw_triangle(int x0, int y0,
                        int x1, int y1,
                        int x2, int y2, color_t color);
void gfx_draw_ellipse(int cx, int cy, int rx, int ry, color_t color);
void gfx_draw_ellipse_filled(int cx, int cy, int rx, int ry, color_t color);
void gfx_draw_arc(int cx, int cy, int r,
                  int start_deg, int end_deg,
                  int thickness, color_t color);
void gfx_draw_polygon(const int *pts, int n, color_t color);
void gfx_draw_polygon_filled(const int *pts, int n, color_t color);
void gfx_draw_shadow_rect(int x, int y, int w, int h,
                           int shadow_off, color_t shadow_color);
void gfx_blend_pixel(int x, int y, color_t src, uint8_t alpha);
void gfx_fill_screen(color_t color);
void gfx_draw_hline(int x, int y, int len, color_t color);
void gfx_draw_vline(int x, int y, int len, color_t color);

/* Composite UI widgets (kernel-side helpers used by userland too) */
void gfx_draw_progress_bar(int x, int y, int w, int h,
                            int percent,          /* 0-100 */
                            color_t bar_color,
                            color_t bg_color);

void gfx_draw_icon(int x, int y, int size,
                   color_t bg, color_t fg,
                   const char *label);

#endif /* GFX_EXTENDED_H */
