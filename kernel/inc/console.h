#ifndef CONSOLE_H
#define CONSOLE_H

#include "stdint.h"

// Max dimensions for buffers (static to avoid early kmalloc)
#define CONSOLE_MAX_WIDTH   160
#define CONSOLE_MAX_HEIGHT  100

// Default colors
#define CONSOLE_FG_DEFAULT  0xFFFFFF  // White
#define CONSOLE_BG_DEFAULT  0x000000  // Black

extern int cursor_x;
extern int cursor_y;
extern int console_width;
extern int console_height;

void console_init(void);
void console_clear(void);
void console_putchar(char c);
void console_puts(const char *s);
void console_printf(const char *fmt, ...);
void console_set_fg(uint32_t color);
void console_set_bg(uint32_t color);
void console_scroll(int lines);
void console_update_cursor(void);
void console_set_cursor(int x, int y);
void console_get_cursor(int *x, int *y);
void console_set_cursor_visible(int visible);

#endif