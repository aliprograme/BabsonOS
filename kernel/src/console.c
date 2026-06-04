#include "console.h"
#include "framebuffer.h"
#include "font8x16.h"
#include "memory.h"
#include "util.h"

#define FONT_WIDTH   8
#define FONT_HEIGHT  16

int console_width = 80;
int console_height = 25;

static uint32_t fg_color = CONSOLE_FG_DEFAULT;
static uint32_t bg_color = CONSOLE_BG_DEFAULT;

int cursor_x = 0;
int cursor_y = 0;
static int cursor_visible = 1;
static int cursor_blink_on = 1;

// Static buffers to ensure stability during early boot and task switching.
static uint16_t char_buffer[CONSOLE_MAX_HEIGHT][CONSOLE_MAX_WIDTH];
static uint32_t fg_buffer[CONSOLE_MAX_HEIGHT][CONSOLE_MAX_WIDTH];
static uint32_t bg_buffer[CONSOLE_MAX_HEIGHT][CONSOLE_MAX_WIDTH];

static framebuffer_t *fb;

void console_init(void)
{
    fb = fb_get();
    if (fb && fb_is_initialized()) {
        console_width = fb->width / FONT_WIDTH;
        console_height = fb->height / FONT_HEIGHT;
        if (console_width > CONSOLE_MAX_WIDTH) console_width = CONSOLE_MAX_WIDTH;
        if (console_height > CONSOLE_MAX_HEIGHT) console_height = CONSOLE_MAX_HEIGHT;
    }
    console_clear();
}

void console_clear(void)
{
    if (fb_is_initialized()) {
        fb_fill(bg_color);
    }

    for (int y = 0; y < CONSOLE_MAX_HEIGHT; y++) {
        for (int x = 0; x < CONSOLE_MAX_WIDTH; x++) {
            char_buffer[y][x] = ' ';
            fg_buffer[y][x] = fg_color;
            bg_buffer[y][x] = bg_color;
        }
    }

    cursor_x = 0;
    cursor_y = 0;
}

static void draw_char_at(int gx, int gy, char c, uint32_t fg, uint32_t bg)
{
    if (gx < 0 || gx >= console_width || gy < 0 || gy >= console_height)
        return;

    if (!fb_is_initialized()) return;

    const uint8_t *glyph = font8x16[(unsigned char)c];
    int px = gx * FONT_WIDTH;
    int py = gy * FONT_HEIGHT;

    for (int row = 0; row < FONT_HEIGHT; row++) {
        for (int col = 0; col < FONT_WIDTH; col++) {
            fb_putpixel(px + col, py + row, bg);
        }
    }

    for (int row = 0; row < FONT_HEIGHT; row++) {
        uint8_t row_bits = glyph[row];
        for (int col = 0; col < FONT_WIDTH; col++) {
            if (row_bits & (0x80 >> col)) {
                fb_putpixel(px + col, py + row, fg);
            }
        }
    }
}

static void redraw_console(void)
{
    for (int y = 0; y < console_height; y++) {
        for (int x = 0; x < console_width; x++) {
            draw_char_at(x, y, (char)char_buffer[y][x], fg_buffer[y][x], bg_buffer[y][x]);
        }
    }
}

void console_scroll(int lines)
{
    if (lines <= 0) return;
    if (lines > console_height) lines = console_height;

    if (fb_is_initialized()) {
        console_set_cursor_visible(0);
        fb_scroll(lines, bg_color);
    }

    for (int y = 0; y < console_height - lines; y++) {
        for (int x = 0; x < console_width; x++) {
            char_buffer[y][x] = char_buffer[y + lines][x];
            fg_buffer[y][x] = fg_buffer[y + lines][x];
            bg_buffer[y][x] = bg_buffer[y + lines][x];
        }
    }

    for (int y = console_height - lines; y < console_height; y++) {
        for (int x = 0; x < console_width; x++) {
            char_buffer[y][x] = ' ';
            fg_buffer[y][x] = fg_color;
            bg_buffer[y][x] = bg_color;
        }
    }

    cursor_y -= lines;
    if (cursor_y < 0) cursor_y = 0;

    if (fb_is_initialized()) {
        console_set_cursor_visible(1);
    }
}

void console_putchar(char c)
{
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
                cursor_x = console_width - 1;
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
            if (cursor_x >= console_width) {
                cursor_x = 0;
                cursor_y++;
            }
            if (cursor_y >= console_height) {
                console_scroll(1);
            }
            char_buffer[cursor_y][cursor_x] = c;
            fg_buffer[cursor_y][cursor_x] = fg_color;
            bg_buffer[cursor_y][cursor_x] = bg_color;
            draw_char_at(cursor_x, cursor_y, c, fg_color, bg_color);
            cursor_x++;
            break;
    }

    if (cursor_y >= console_height) {
        console_scroll(1);
    }

    if (cursor_visible) {
        draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     bg_color, fg_color);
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
    if (cursor_visible) {
        draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     bg_color, fg_color);
    }
}

void console_set_cursor(int x, int y)
{
    if (cursor_visible) {
         draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     fg_buffer[cursor_y][cursor_x], bg_buffer[cursor_y][cursor_x]);
    }

    cursor_x = x;
    cursor_y = y;

    if (cursor_x < 0) cursor_x = 0;
    if (cursor_x >= console_width) cursor_x = console_width - 1;
    if (cursor_y < 0) cursor_y = 0;
    if (cursor_y >= console_height) cursor_y = console_height - 1;

    console_update_cursor();
}

void console_get_cursor(int *x, int *y)
{
    if (x) *x = cursor_x;
    if (y) *y = cursor_y;
}

void console_set_cursor_visible(int visible)
{
    if (cursor_visible == visible) return;

    if (cursor_visible) {
        // Erase current cursor
        draw_char_at(cursor_x, cursor_y, (char)char_buffer[cursor_y][cursor_x],
                     fg_buffer[cursor_y][cursor_x], bg_buffer[cursor_y][cursor_x]);
    }

    cursor_visible = visible;

    if (cursor_visible) {
        console_update_cursor();
    }
}
