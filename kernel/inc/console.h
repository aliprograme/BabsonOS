#ifndef CONSOLE_H
#define CONSOLE_H

#include "stdint.h"

// Add to console.h
extern int console_cursor_x;
extern int console_cursor_y;

// Console dimensions (in characters)
#define CONSOLE_WIDTH   80
#define CONSOLE_HEIGHT  25

// Default colors
#define CONSOLE_FG_DEFAULT  0xAAAAAA  // Light grey
#define CONSOLE_BG_DEFAULT  0x000000  // Black

void console_init(void);
void console_clear(void);
void console_putchar(char c);
void console_puts(const char *s);
void console_printf(const char *fmt, ...);
void console_set_fg(uint32_t color);
void console_set_bg(uint32_t color);
void console_scroll(int lines);
void console_update_cursor(void);

#endif