#include "serial.h"
#include "util.h"   // for outPortB / inPortB

#define COM1 0x3F8

void serial_init()
{
    outPortB(COM1 + 1, 0x00);
    outPortB(COM1 + 3, 0x80);
    outPortB(COM1 + 0, 0x03);
    outPortB(COM1 + 1, 0x00);
    outPortB(COM1 + 3, 0x03);
    outPortB(COM1 + 2, 0xC7);
    outPortB(COM1 + 4, 0x0B);
}

void serial_write_char(char c)
{
    while (!(inPortB(COM1 + 5) & 0x20));
    outPortB(COM1, c);
}

void serial_write(const char *s)
{
    while (*s)
        serial_write_char(*s++);
}