#include "vga.h"
#include "util.h"
#include "input.h"

uint16_t column = 0;
uint16_t line = 0;
uint16_t *const vga = (uint16_t *const)0xC00B8000;
const uint16_t defaultColor = (COLOR8_LIGHT_GREY << 8) | (COLOR8_BLACK << 12);
uint16_t currentColor = defaultColor;
extern int start_line;

void Reset()
{
    line = 0;
    column = 0;
    currentColor = defaultColor;

    for (uint16_t y = 0; y < VGA_HEIGHT; y++)
    {
        for (uint16_t x = 0; x < VGA_WIDTH; x++)
        {
            vga[y * VGA_WIDTH + x] = ' ' | defaultColor;
        }
    }
}

// In vga.c
void newLine(){
    if (line < VGA_HEIGHT - 1){
        line++;
        column = 0;
    } else {
        scrollUp();
        line = VGA_HEIGHT - 1; // Stay on the bottom row
        column = 0;
    }
}

void scrollUp(){
    // Move rows 1-24 up to 0-23
    for (uint16_t y = 1; y < VGA_HEIGHT; y++){
        for (uint16_t x = 0; x < VGA_WIDTH; x++){
            vga[(y - 1) * VGA_WIDTH + x] = vga[y * VGA_WIDTH + x];
        }
    }

    // Clear the last line
    for (uint16_t x = 0; x < VGA_WIDTH; x++){
        vga[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = ' ' | currentColor;
    }

    // CRITICAL: Move the prompt's reference point up too!
    if (start_line > 0) {
        start_line--;
    }
}

void update_cursor()
{
    uint16_t pos = line * VGA_WIDTH + column;

    outPortB(0x3D4, 0x0F);
    outPortB(0x3D5, (uint8_t)(pos & 0xFF));

    outPortB(0x3D4, 0x0E);
    outPortB(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void print(const char *s)
{
    while (*s)
    {
        switch (*s)
        {
        case '\n':
            newLine();
            break;
        case '\r':
            column = 0;
            break;
        case '\b':
            if (column == 0)
            {
                if (line > 0)
                {
                    line--;
                    column = VGA_WIDTH - 1; // Go to the very last char of previous line
                }
                else
                {
                    break; // Can't go back further than 0,0
                }
            }
            else
            {
                column--;
            }
            // Clear the character at the NEW position
            vga[line * VGA_WIDTH + column] = ' ' | currentColor;
            break;
        case '\t':
            if (column == VGA_WIDTH)
            {
                newLine();
            }
            uint16_t tabLen = 4 - (column % 4);
            while (tabLen != 0)
            {
                vga[line * VGA_WIDTH + (column++)] = ' ' | currentColor;
                tabLen--;
            }
            break;
        default:
            if (column == VGA_WIDTH)
            {
                newLine();
            }

            vga[line * VGA_WIDTH + (column++)] = *s | currentColor;
            break;
        }
        s++;
    }
}