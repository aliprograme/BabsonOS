#include "keyboard_buffer.h"
#include "util.h"

static char keyboard_buffer[256];
static uint32_t keyboard_index = 0;

volatile bool keyboard_line_ready = false;

void keyboard_buffer_add(char c)
{
    if (keyboard_index >= sizeof(keyboard_buffer) - 1)
        return;

    keyboard_buffer[keyboard_index++] = c;
    keyboard_buffer[keyboard_index] = '\0';

    if (c == '\n')
    {
        keyboard_line_ready = true;
    }
}

uint32_t keyboard_buffer_read(char *out, uint32_t max)
{
    while (!keyboard_line_ready)
    {
        __asm__ volatile("sti; hlt; cli");
    }

    uint32_t i = 0;

    while (i < max - 1 && keyboard_buffer[i])
    {
        out[i] = keyboard_buffer[i];
        i++;
    }

    out[i] = '\0';

    memset(keyboard_buffer, 0, sizeof(keyboard_buffer));
    keyboard_index = 0;
    keyboard_buffer[0] = '\0';
    keyboard_line_ready = false;

    return i;
}

bool keyboard_buffer_has_data(void)
{
    return keyboard_index > 0;
}