#pragma once

#include "stdint.h"
#include "stdbool.h"

extern volatile bool keyboard_line_ready;

void keyboard_buffer_add(char c);

uint32_t keyboard_buffer_read(char *out, uint32_t max);

bool keyboard_buffer_has_data(void);