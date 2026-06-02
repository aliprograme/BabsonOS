#include "console.h"
#include "framebuffer.h"
#include "font8x16.h"
#include "memory.h"
#include "util.h"

#define FONT_WIDTH   8
#define FONT_HEIGHT  16

static uint32_t fg_color = CONSOLE_FG_DEFAULT;
static uint32_t bg_color = CONSOLE_BG_DEFAULT;
// static int cursor_x = 0;
// static int cursor_y = 0;
// In console.c - change from static to global
int cursor_x = 0;   // was: static int cursor_x
int cursor_y = 0;   // was: static int cursor_y
static int cursor_visible = 1;

// Simple cursor blink state
static uint32_t cursor_blink_counter = 0;
static int cursor_blink_on = 1;

// Character grid buffer for scrolling/redraw
static uint16_t char_buffer[CONSOLE_HEIGHT][CONSOLE_WIDTH];
static uint32_t fg_buffer[CONSOLE_HEIGHT][CONSOLE_WIDTH];
static uint32_t bg_buffer[CONSOLE_HEIGHT][CONSOLE_WIDTH];

static framebuffer_t *fb;

void console_init(void)
{
    fb = fb_get();
    console_clear();
}

void console_clear(void)
{
    fb_fill(bg_color);

    for (int y = 0; y < CONSOLE_HEIGHT; y++) {
        for (int x = 0; x < CONSOLE_WIDTH; x++) {
            char_buffer[y][x] = ' ';
            fg_buffer[y][x] = fg_color;
            bg_buffer[y][x] = bg_color;
        }
    }

    cursor_x = 0;
    cursor_y = 0;
}

// Draw a single character at grid position (gx, gy)
static void draw_char_at(int gx, int gy, char c, uint32_t fg, uint32_t bg)
{
    if (gx < 0 || gx >= CONSOLE_WIDTH || gy < 0 || gy >= CONSOLE_HEIGHT)
        return;

    const uint8_t *glyph = font8x16[(unsigned char)c];
    int px = gx * FONT_WIDTH;
    int py = gy * FONT_HEIGHT;

    // Draw background rectangle
    for (int row = 0; row < FONT_HEIGHT; row++) {
        for (int col = 0; col < FONT_WIDTH; col++) {
            fb_putpixel(px + col, py + row, bg);
        }
    }

    // Draw glyph pixels
    for (int row = 0; row < FONT_HEIGHT; row++) {
        uint8_t row_bits = glyph[row];
        for (int col = 0; col < FONT_WIDTH; col++) {
            if (row_bits & (0x80 >> col)) {
                fb_putpixel(px + col, py + row, fg);
            }
        }
    }
}

// Redraw the entire console from buffer
static void redraw_console(void)
{
    for (int y = 0; y < CONSOLE_HEIGHT; y++) {
        for (int x = 0; x < CONSOLE_WIDTH; x++) {
            draw_char_at(x, y, (char)char_buffer[y][x], fg_buffer[y][x], bg_buffer[y][x]);
        }
    }
}

void console_scroll(int lines)
{
    if (lines <= 0) return;
    if (lines > CONSOLE_HEIGHT) lines = CONSOLE_HEIGHT;

    // Scroll character buffers up
    for (int y = 0; y < CONSOLE_HEIGHT - lines; y++) {
        for (int x = 0; x < CONSOLE_WIDTH; x++) {
            char_buffer[y][x] = char_buffer[y + lines][x];
            fg_buffer[y][x] = fg_buffer[y + lines][x];
            bg_buffer[y][x] = bg_buffer[y + lines][x];
        }
    }

    // Clear new lines at bottom
    for (int y = CONSOLE_HEIGHT - lines; y < CONSOLE_HEIGHT; y++) {
        for (int x = 0; x < CONSOLE_WIDTH; x++) {
            char_buffer[y][x] = ' ';
            fg_buffer[y][x] = fg_color;
            bg_buffer[y][x] = bg_color;
        }
    }

    cursor_y -= lines;
    if (cursor_y < 0) cursor_y = 0;

    redraw_console();
}

void console_putchar(char c)
{
    // Handle cursor blink - erase old cursor first
    if (cursor_visible && cursor_blink_on) {
        draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     fg_buffer[cursor_y][cursor_x], bg_buffer[cursor_y][cursor_x]);
    }

    switch (c) {
        case '\n':
            cursor_x = 0;
            cursor_y++;
            break;
        case '\r':
            cursor_x = 0;
            break;
        case '\b':
            if (cursor_x > 0) {
                cursor_x--;
            } else if (cursor_y > 0) {
                cursor_y--;
                cursor_x = CONSOLE_WIDTH - 1;
            }
            char_buffer[cursor_y][cursor_x] = ' ';
            fg_buffer[cursor_y][cursor_x] = fg_color;
            bg_buffer[cursor_y][cursor_x] = bg_color;
            draw_char_at(cursor_x, cursor_y, ' ', fg_color, bg_color);
            break;
        case '\t':
            {
                int spaces = 4 - (cursor_x % 4);
                if (spaces == 0) spaces = 4;
                while (spaces--) {
                    console_putchar(' ');
                }
                return;
            }
        default:
            if (cursor_x >= CONSOLE_WIDTH) {
                cursor_x = 0;
                cursor_y++;
            }
            if (cursor_y >= CONSOLE_HEIGHT) {
                console_scroll(1);
            }
            char_buffer[cursor_y][cursor_x] = c;
            fg_buffer[cursor_y][cursor_x] = fg_color;
            bg_buffer[cursor_y][cursor_x] = bg_color;
            draw_char_at(cursor_x, cursor_y, c, fg_color, bg_color);
            cursor_x++;
            break;
    }

    if (cursor_y >= CONSOLE_HEIGHT) {
        console_scroll(1);
    }

    // Draw cursor
    if (cursor_visible) {
        draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     bg_color, fg_color);  // Inverted cursor
    }
}

void console_puts(const char *s)
{
    while (*s) {
        console_putchar(*s++);
    }
}

void console_set_fg(uint32_t color)
{
    fg_color = color;
}

void console_set_bg(uint32_t color)
{
    bg_color = color;
}

void console_update_cursor(void)
{
    // Draw cursor at current position (inverted colors)
    if (cursor_visible) {
        draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     bg_color, fg_color);
    }
}