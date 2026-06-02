#include "vga.h"
#include "stdint.h"
#include "stdio.h"
#include "input.h"

#define MAX_INPUT 256
#define VGA_WIDTH 80

char input_buffer[MAX_INPUT];
int input_length = 0;
int cursor_pos = 0;
int prompt_offset = 2;
int start_line = 0; 

extern uint16_t column;
extern uint16_t line;
extern uint16_t* const vga ;
extern uint16_t currentColor;


// ================= INSERT =================
void insert_char(char c)
{
    for (int i = input_length; i > cursor_pos; i--) {
        input_buffer[i] = input_buffer[i - 1];
    }

    input_buffer[cursor_pos] = c;
    input_length++;
    cursor_pos++;
}

// Add this to your global variables in input.c


// Call this when you first print the prompt (e.g., in main or after a command)
void update_start_line() {
    start_line = line;
}
void redraw_line() {
    int total_chars = 2 + input_length;
    int needed_rows = (total_chars + VGA_WIDTH - 1) / VGA_WIDTH;  // Proper ceiling

    if (needed_rows > VGA_HEIGHT) {
        needed_rows = VGA_HEIGHT;
    }

    while (start_line + needed_rows > VGA_HEIGHT && start_line > 0) {
        scrollUp();
    }

    if (start_line + needed_rows > VGA_HEIGHT) {
        start_line = 0;
    }

    int cur_v_line = start_line;
    int cur_v_col = 0;

    // Draw Prompt
    vga[cur_v_line * VGA_WIDTH + (cur_v_col++)] = '>' | currentColor;
    vga[cur_v_line * VGA_WIDTH + (cur_v_col++)] = ' ' | currentColor;

    // Draw Buffer
    for (int i = 0; i < input_length; i++) {
        if (cur_v_col >= VGA_WIDTH) {
            cur_v_col = 0;
            cur_v_line++;
        }
        if (cur_v_line < VGA_HEIGHT) {
            vga[cur_v_line * VGA_WIDTH + cur_v_col] = input_buffer[i] | currentColor;
        }
        cur_v_col++;
    }

    // Clear tail
    int clear_line = cur_v_line;
    int clear_col = cur_v_col;
    for (int i = 0; i < 80; i++) {
        if (clear_col >= VGA_WIDTH) {
            clear_col = 0;
            clear_line++;
        }
        if (clear_line < VGA_HEIGHT) {
            vga[clear_line * VGA_WIDTH + clear_col] = ' ' | currentColor;
        }
        clear_col++;
    }

    // Update global cursor
    int cursor_total = 2 + cursor_pos;
    line = start_line + (cursor_total / VGA_WIDTH);
    column = cursor_total % VGA_WIDTH;
    
    // Clamp line to screen bounds
    if (line >= VGA_HEIGHT) {
        line = VGA_HEIGHT - 1;
    }

    update_cursor();
}
// ================= MOVE LEFT =================
void move_cursor_left()
{
    if (cursor_pos > 0) {
        cursor_pos--;
    }
    redraw_line();
}

// ================= MOVE RIGHT =================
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

    // shift left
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
    input_buffer[input_length] = '\0'; // null terminate
    return input_buffer;
}

void clear_input_buffer()
{
    input_length = 0;
    cursor_pos = 0;
}