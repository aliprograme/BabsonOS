#include "stdio.h"
#include "vga.h"
#include "serial.h"
#include "framebuffer.h"

const char lowerChars[] = "0123456789abcdef";
const char upperChars[] = "0123456789ABCDEF";

void putc(char c)
{
    serial_write_char(c);
    if (fb_is_initialized()) {
        char str[2] = {c, '\0'};
        fb_puts(str, 0xFFFFFF);
    }
}

void puts(const char* s)
{
    while (*s)
        putc(*s++);
}


// void puts(const char* s) {
//     print(s);
// }

void printf(const char* fmt, ...) {
    int* argp = (int*)&fmt;
    argp++; 

    int state = PRINTF_STATE_START;
    int length = PRINTF_LENGTH_START;

    while (*fmt) {
        switch (state) {
            case PRINTF_STATE_START:
                if (*fmt == '%') state = PRINTF_STATE_LENGTH;
                else putc(*fmt);
                break;

            case PRINTF_STATE_LENGTH:
                if (*fmt == 'h') { length = PRINTF_LENGTH_SHORT; state = PRINTF_STATE_SHORT; }
                else if (*fmt == 'l') { length = PRINTF_LENGTH_LONG; state = PRINTF_STATE_LONG; }
                else goto SPEC;
                break;

            case PRINTF_STATE_SHORT:
                if (*fmt == 'h') { length = PRINTF_LENGTH_SHORT_SHORT; state = PRINTF_STATE_SPEC; }
                else goto SPEC;
                break;

            case PRINTF_STATE_LONG:
                if (*fmt == 'l') { length = PRINTF_LENGTH_LONG_LONG; state = PRINTF_STATE_SPEC; }
                else goto SPEC;
                break;

            case PRINTF_STATE_SPEC:
            SPEC: {
                bool upper = (*fmt == 'X');
                switch (*fmt) {
                    case 'c': putc((char)*argp++); break;
                    case 's': puts(*(const char**)argp++); break;
                    case 'd': case 'i': argp = printf_number(argp, length, true, 10, false); break;
                    case 'u': argp = printf_number(argp, length, false, 10, false); break;
                    case 'X': case 'x': case 'p': 
                        if (*fmt == 'p') puts("0x");
                        argp = printf_number(argp, length, false, 16, upper); 
                        break;
                    case 'o': argp = printf_number(argp, length, false, 8, false); break;
                    case '%': putc('%'); break;
                }
                state = PRINTF_STATE_START;
                length = PRINTF_LENGTH_START;
                break;
            }
        }
        fmt++;
    }
}

int* printf_number(int* argp, int length, int sign, int radix, int upper) {
    char buffer[64];
    uint64_t number;
    int is_negative = 0;
    const char* chars = upper ? upperChars : lowerChars;

    // Extracting the number based on length
    if (length == PRINTF_LENGTH_LONG_LONG) {
        number = *(uint64_t*)argp;
        argp += 2;
        if (sign && (int64_t)number < 0) {
            is_negative = true;
            number = -(int64_t)number;
        }
    } else {
        uint32_t val = (uint32_t)*argp++;
        if (sign && (int32_t)val < 0) {
            is_negative = true;
            number = -(int32_t)val;
        } else {
            number = val;
        }
    }

    int pos = 0;
    do {
        uint64_t q;
        uint32_t r;
        x86_div64_32(number, (uint32_t)radix, &q, &r);
        buffer[pos++] = chars[r];
        number = q;
    } while (number > 0);

    if (is_negative) putc('-');
    while (--pos >= 0) putc(buffer[pos]);

    return argp;
}