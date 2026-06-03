#ifndef _STDARG_H
#define _STDARG_H

/*
 * stdarg.h - Variable argument list support for BabsonOS
 * 
 * For x86 (32-bit) with GCC/Clang, va_list is just a char* pointer
 * that walks the stack. This implementation uses compiler builtins
 * if available, otherwise falls back to manual stack walking.
 */

#if defined(__GNUC__) || defined(__clang__)
    /* Use compiler builtins for va_list */
    #define va_list     __builtin_va_list
    #define va_start    __builtin_va_start
    #define va_end      __builtin_va_end
    #define va_arg      __builtin_va_arg
    #define va_copy     __builtin_va_copy
#else
    /* Manual implementation for non-GCC compilers */
    typedef char *va_list;

    #define _INTSIZEOF(n)   ((sizeof(n) + sizeof(int) - 1) & ~(sizeof(int) - 1))
    #define va_start(ap, v) (ap = (va_list)&v + _INTSIZEOF(v))
    #define va_arg(ap, t)   (*(t *)((ap += _INTSIZEOF(t)) - _INTSIZEOF(t)))
    #define va_end(ap)      (ap = (va_list)0)
    #define va_copy(dst, src) ((dst) = (src))
#endif

#endif
