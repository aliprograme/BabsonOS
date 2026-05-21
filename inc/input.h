#ifndef INPUT_H
#define INPUT_H

extern int input_length;
extern int cursor_pos;
extern int start_line;

void insert_char(char c);
void move_cursor_left();
void move_cursor_right();
void redraw_line();
void delete_char_before();
void delete_char_at();
void update_start_line();

char* get_input_buffer();
void clear_input_buffer();

#endif