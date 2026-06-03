/*
 * printf.c - Full formatted output implementation for BabsonOS
 */

#include "stdio.h"
#include "stdarg.h"
#include "string.h"
#include "stdlib.h"

/* ============================================================================
 * INTERNAL HELPERS
 * ============================================================================ */

/* Write a single character to a file descriptor */
static void _fd_putc(int fd, char c)
{
    sys_write(fd, &c, 1);
}

/* Write a string to a file descriptor */
static void _fd_puts(int fd, const char *str)
{
    if (str)
        sys_write(fd, str, strlen(str));
}

/* Write a string with a maximum length to a file descriptor */
static void _fd_putsn(int fd, const char *str, int len)
{
    if (str && len > 0)
        sys_write(fd, str, len);
}

/* ============================================================================
 * NUMBER FORMATTING
 * ============================================================================ */

/* Format an unsigned integer into a buffer with given base */
static int _format_uint(char *buf, unsigned int value, int base, 
                        int uppercase, int pad_width, char pad_char,
                        int alternate, int *prefix_len)
{
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[64];
    int i = 0;
    int len = 0;

    if (base < 2 || base > 16)
        base = 10;

    /* Handle zero specially */
    if (value == 0) {
        tmp[i++] = '0';
    } else {
        while (value > 0) {
            tmp[i++] = digits[value % base];
            value /= base;
        }
    }

    /* Calculate prefix length (for alternate form) */
    *prefix_len = 0;
    if (alternate) {
        if (base == 16) *prefix_len = 2;  /* "0x" or "0X" */
        else if (base == 8) *prefix_len = 1;  /* "0" */
    }

    /* Calculate total length needed */
    int num_len = i;
    int total_len = num_len;
    if (total_len < pad_width)
        total_len = pad_width;
    total_len += *prefix_len;

    /* Build output in buf (right-aligned by default) */
    int pos = 0;

    /* Add prefix */
    if (alternate) {
        if (base == 16) {
            buf[pos++] = '0';
            buf[pos++] = uppercase ? 'X' : 'x';
        } else if (base == 8 && !(num_len == 1 && tmp[0] == '0')) {
            buf[pos++] = '0';
        }
    }

    /* Add padding */
    int padding = pad_width - num_len;
    if (padding > 0) {
        for (int p = 0; p < padding; p++)
            buf[pos++] = pad_char;
    }

    /* Add digits (reverse tmp) */
    while (i > 0) {
        buf[pos++] = tmp[--i];
    }

    buf[pos] = '\0';
    return pos;
}

/* Format a signed integer */
static int _format_int(char *buf, int value, int base,
                       int show_sign, int space_sign,
                       int pad_width, char pad_char)
{
    int pos = 0;
    int negative = 0;
    unsigned int uvalue;

    if (value < 0 && base == 10) {
        negative = 1;
        uvalue = (unsigned int)(-value);
    } else {
        uvalue = (unsigned int)value;
    }

    /* Handle sign */
    if (negative) {
        buf[pos++] = '-';
    } else if (show_sign && base == 10) {
        buf[pos++] = '+';
    } else if (space_sign && base == 10) {
        buf[pos++] = ' ';
    }

    /* Format the absolute value */
    int prefix_len = 0;
    char num_buf[64];
    int num_len = _format_uint(num_buf, uvalue, base, 0, 
                                pad_width > 0 ? pad_width - 1 : 0, 
                                pad_char, 0, &prefix_len);

    /* Copy number part */
    for (int i = 0; i < num_len; i++)
        buf[pos++] = num_buf[i];

    buf[pos] = '\0';
    return pos;
}

/* Format a pointer */
static int _format_ptr(char *buf, void *ptr)
{
    int pos = 0;
    buf[pos++] = '0';
    buf[pos++] = 'x';

    unsigned int value = (unsigned int)ptr;
    const char *digits = "0123456789abcdef";
    char tmp[16];
    int i = 0;

    if (value == 0) {
        tmp[i++] = '0';
    } else {
        while (value > 0) {
            tmp[i++] = digits[value % 16];
            value /= 16;
        }
    }

    /* Pad to 8 hex digits */
    while (i < 8) {
        tmp[i++] = '0';
    }

    while (i > 0) {
        buf[pos++] = tmp[--i];
    }

    buf[pos] = '\0';
    return pos;
}

/* ============================================================================
 * VFPRINTF - Core formatting engine
 * ============================================================================ */

typedef struct {
    char *buf;
    uint32_t size;
    uint32_t pos;
    int fd;
    int count;
} _output_ctx;

static void _ctx_putc(_output_ctx *ctx, char c)
{
    if (ctx->buf) {
        /* String output (sprintf/snprintf) */
        if (ctx->pos < ctx->size - 1) {
            ctx->buf[ctx->pos++] = c;
            ctx->buf[ctx->pos] = '\0';
        }
    } else {
        /* File descriptor output (printf/fprintf) */
        _fd_putc(ctx->fd, c);
    }
    ctx->count++;
}

static void _ctx_puts(_output_ctx *ctx, const char *str)
{
    if (!str) str = "(null)";
    while (*str) {
        _ctx_putc(ctx, *str++);
    }
}

static void _ctx_putsn(_output_ctx *ctx, const char *str, int len)
{
    if (!str) str = "(null)";
    for (int i = 0; i < len && str[i]; i++) {
        _ctx_putc(ctx, str[i]);
    }
}

static int _vformat(_output_ctx *ctx, const char *format, va_list args)
{
    const char *p = format;

    while (*p) {
        if (*p != '%') {
            _ctx_putc(ctx, *p++);
            continue;
        }

        p++;  /* Skip '%' */

        /* Parse flags */
        int left_align = 0;
        int show_sign = 0;
        int space_sign = 0;
        int alternate = 0;
        int zero_pad = 0;

        while (*p) {
            if (*p == '-') left_align = 1;
            else if (*p == '+') show_sign = 1;
            else if (*p == ' ') space_sign = 1;
            else if (*p == '#') alternate = 1;
            else if (*p == '0') zero_pad = 1;
            else break;
            p++;
        }

        /* Parse width */
        int width = 0;
        if (*p >= '0' && *p <= '9') {
            while (*p >= '0' && *p <= '9') {
                width = width * 10 + (*p - '0');
                p++;
            }
        } else if (*p == '*') {
            width = va_arg(args, int);
            p++;
        }

        /* Parse precision */
        int precision = -1;
        if (*p == '.') {
            p++;
            precision = 0;
            if (*p >= '0' && *p <= '9') {
                while (*p >= '0' && *p <= '9') {
                    precision = precision * 10 + (*p - '0');
                    p++;
                }
            } else if (*p == '*') {
                precision = va_arg(args, int);
                p++;
            }
        }

        /* Parse length modifier (ignore for 32-bit) */
        if (*p == 'l' || *p == 'h' || *p == 'z' || *p == 'j' || *p == 't' || *p == 'L') {
            p++;
            if (*p == 'l' || *p == 'h') {
                p++;  /* ll, hh */
            }
        }

        /* Parse conversion specifier */
        char spec = *p++;
        char buf[128];
        int len;

        switch (spec) {
            case '%':
                _ctx_putc(ctx, '%');
                break;

            case 'c': {
                char c = (char)va_arg(args, int);
                if (left_align) {
                    _ctx_putc(ctx, c);
                    for (int i = 1; i < width; i++)
                        _ctx_putc(ctx, ' ');
                } else {
                    for (int i = 1; i < width; i++)
                        _ctx_putc(ctx, ' ');
                    _ctx_putc(ctx, c);
                }
                break;
            }

            case 's': {
                const char *str = va_arg(args, const char *);
                if (!str) str = "(null)";
                int str_len = strlen(str);
                if (precision >= 0 && str_len > precision)
                    str_len = precision;

                if (left_align) {
                    _ctx_putsn(ctx, str, str_len);
                    for (int i = str_len; i < width; i++)
                        _ctx_putc(ctx, ' ');
                } else {
                    for (int i = str_len; i < width; i++)
                        _ctx_putc(ctx, ' ');
                    _ctx_putsn(ctx, str, str_len);
                }
                break;
            }

            case 'd':
            case 'i': {
                int value = va_arg(args, int);
                len = _format_int(buf, value, 10, show_sign, space_sign,
                                  width, zero_pad ? '0' : ' ');
                _ctx_puts(ctx, buf);
                break;
            }

            case 'u': {
                unsigned int value = va_arg(args, unsigned int);
                int prefix_len = 0;
                len = _format_uint(buf, value, 10, 0, width, 
                                   zero_pad ? '0' : ' ', 0, &prefix_len);
                _ctx_puts(ctx, buf);
                break;
            }

            case 'x': {
                unsigned int value = va_arg(args, unsigned int);
                int prefix_len = 0;
                len = _format_uint(buf, value, 16, 0, width,
                                   zero_pad ? '0' : ' ', alternate, &prefix_len);
                _ctx_puts(ctx, buf);
                break;
            }

            case 'X': {
                unsigned int value = va_arg(args, unsigned int);
                int prefix_len = 0;
                len = _format_uint(buf, value, 16, 1, width,
                                   zero_pad ? '0' : ' ', alternate, &prefix_len);
                _ctx_puts(ctx, buf);
                break;
            }

            case 'o': {
                unsigned int value = va_arg(args, unsigned int);
                int prefix_len = 0;
                len = _format_uint(buf, value, 8, 0, width,
                                   zero_pad ? '0' : ' ', alternate, &prefix_len);
                _ctx_puts(ctx, buf);
                break;
            }

            case 'b': {  /* Non-standard: binary */
                unsigned int value = va_arg(args, unsigned int);
                int prefix_len = 0;
                len = _format_uint(buf, value, 2, 0, width,
                                   zero_pad ? '0' : ' ', alternate, &prefix_len);
                _ctx_puts(ctx, buf);
                break;
            }

            case 'p': {
                void *ptr = va_arg(args, void *);
                len = _format_ptr(buf, ptr);
                _ctx_puts(ctx, buf);
                break;
            }

            case 'n': {
                int *count_ptr = va_arg(args, int *);
                if (count_ptr)
                    *count_ptr = ctx->count;
                break;
            }

            default:
                /* Unknown specifier - output as-is */
                _ctx_putc(ctx, '%');
                _ctx_putc(ctx, spec);
                break;
        }
    }

    return ctx->count;
}

/* ============================================================================
 * PUBLIC API
 * ============================================================================ */

/* Print a single character */
void putc(char c)
{
    sys_write(STDOUT_FILENO, &c, 1);
}

/* Print a string followed by newline */
void puts(const char *str)
{
    if (str) {
        sys_write(STDOUT_FILENO, str, strlen(str));
    }
    putc('\n');
}

/* Print formatted output to stdout */
int printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int ret = vprintf(format, args);
    va_end(args);
    return ret;
}

/* Print formatted output to a file descriptor */
int fprintf(int fd, const char *format, ...)
{
    va_list args;
    va_start(args, format);

    _output_ctx ctx = {
        .buf = NULL,
        .size = 0,
        .pos = 0,
        .fd = fd,
        .count = 0
    };

    int ret = _vformat(&ctx, format, args);
    va_end(args);
    return ret;
}

/* Print formatted output to a string */
int sprintf(char *str, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int ret = vsprintf(str, format, args);
    va_end(args);
    return ret;
}

/* Print formatted output to a string with size limit */
int snprintf(char *str, uint32_t size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int ret = vsnprintf(str, size, format, args);
    va_end(args);
    return ret;
}

/* vprintf - printf with va_list */
int vprintf(const char *format, va_list args)
{
    _output_ctx ctx = {
        .buf = NULL,
        .size = 0,
        .pos = 0,
        .fd = STDOUT_FILENO,
        .count = 0
    };

    return _vformat(&ctx, format, args);
}

/* vsprintf - sprintf with va_list */
int vsprintf(char *str, const char *format, va_list args)
{
    _output_ctx ctx = {
        .buf = str,
        .size = 0xFFFFFFFF,  /* Large size for unlimited */
        .pos = 0,
        .fd = -1,
        .count = 0
    };

    str[0] = '\0';
    return _vformat(&ctx, format, args);
}

/* vsnprintf - snprintf with va_list */
int vsnprintf(char *str, uint32_t size, const char *format, va_list args)
{
    if (size == 0)
        return 0;

    _output_ctx ctx = {
        .buf = str,
        .size = size,
        .pos = 0,
        .fd = -1,
        .count = 0
    };

    str[0] = '\0';
    return _vformat(&ctx, format, args);
}

/* putchar - standard C putchar */
int putchar(int c)
{
    char ch = (char)c;
    sys_write(STDOUT_FILENO, &ch, 1);
    return c;
}

/* getchar - standard C getchar (reads from stdin) */
int getchar(void)
{
    char c;
    int n = sys_read(STDIN_FILENO, &c, 1);
    return (n > 0) ? (int)c : EOF;
}
