#include "stdint.h"
#include "stdio.h"
#include "input.h"
#include "vga.h"
#include "console.h"
#include "framebuffer.h"

#define MAX_INPUT 256
#define NULL ((void*)0)

char input_buffer[MAX_INPUT];
int input_length = 0;
int cursor_pos = 0;
int start_line = 0; 
int start_col = 0;

void insert_char(char c)
{
    if (input_length >= MAX_INPUT - 1) return;

    for (int i = input_length; i > cursor_pos; i--) {
        input_buffer[i] = input_buffer[i - 1];
    }

    input_buffer[cursor_pos] = c;
    input_length++;
    cursor_pos++;
}

void update_start_line() {
    if (fb_is_initialized()) {
        console_get_cursor(&start_col, &start_line);
    } else {
        start_line = line;
        start_col = column;
    }
}

void redraw_line() {
    int width = fb_is_initialized() ? console_width : VGA_WIDTH;
    int height = fb_is_initialized() ? console_height : VGA_HEIGHT;

    if (fb_is_initialized()) {
        console_set_cursor_visible(0);
    }

    int total_chars = start_col + input_length;
    int needed_rows = (total_chars + width - 1) / width;
    // ... rest of logic remains similar, but we wrap it in cursor visibility toggle

    while (start_line + needed_rows > height && start_line > 0) {
        if (fb_is_initialized()) {
            console_scroll(1);
        } else {
            scrollUp();
        }
        start_line--;
    }

    if (start_line < 0) start_line = 0;

    if (fb_is_initialized()) {
        console_set_cursor(start_col, start_line);
    } else {
        line = start_line;
        column = start_col;
    }

    for (int i = 0; i < input_length; i++) {
        if (fb_is_initialized()) {
            console_putchar(input_buffer[i]);
        } else {
            if (column >= VGA_WIDTH) {
                column = 0;
                line++;
            }
            if (line < VGA_HEIGHT) {
                vga[line * VGA_WIDTH + column] = input_buffer[i] | currentColor;
            }
            column++;
        }
    }

    int cur_x, cur_y;
    if (fb_is_initialized()) {
        console_get_cursor(&cur_x, &cur_y);
    } else {
        cur_x = column;
        cur_y = line;
    }

    for (int i = 0; i < 10; i++) {
        if (fb_is_initialized()) {
            int tx, ty;
            console_get_cursor(&tx, &ty);
            if (ty >= height) break;
            console_putchar(' ');
        } else {
            if (cur_x >= VGA_WIDTH) {
                cur_x = 0;
                cur_y++;
            }
            if (cur_y < VGA_HEIGHT) {
                vga[cur_y * VGA_WIDTH + cur_x] = ' ' | currentColor;
            }
            cur_x++;
        }
    }

    int cursor_total = start_col + cursor_pos;
    int final_cursor_x = cursor_total % width;
    int final_cursor_y = start_line + (cursor_total / width);

    if (fb_is_initialized()) {
        console_set_cursor(final_cursor_x, final_cursor_y);
        console_set_cursor_visible(1);
    } else {
        line = final_cursor_y;
        column = final_cursor_x;
        if (line >= VGA_HEIGHT) line = VGA_HEIGHT - 1;
        update_cursor();
    }
}

void move_cursor_left()
{
    if (cursor_pos > 0) {
        cursor_pos--;
    }
    redraw_line();
}

void move_cursor_right()
{
    if (cursor_pos < input_length) {
        cursor_pos++;
    }
    redraw_line();
}

void delete_char_before()
{
    if (cursor_pos == 0) return;

    for (int i = cursor_pos - 1; i < input_length - 1; i++) {
        input_buffer[i] = input_buffer[i + 1];
    }

    input_length--;
    cursor_pos--;

    redraw_line();
}

void delete_char_at()
{
    if (cursor_pos >= input_length) return;

    for (int i = cursor_pos; i < input_length - 1; i++) {
        input_buffer[i] = input_buffer[i + 1];
    }

    input_length--;

    redraw_line();
}

char* get_input_buffer()
{
    input_buffer[input_length] = '\0';
    return input_buffer;
}

void clear_input_buffer()
{
    input_length = 0;
    cursor_pos = 0;
}
