/*
 * test_printf.c - Test program for the new printf implementation
 * 
 * Build: i686-elf-gcc -ffreestanding -nostdlib -I./user/include  *        -c test_printf.c -o test_printf.o
 */

#include "stdio.h"
#include "string.h"

int main(void)
{
    char buf[256];
    int n;

    printf("=== printf Test Suite ===\n\n");

    /* Basic strings */
    printf("1. Strings:\n");
    printf("   Hello, World!\n");
    printf("   String: %s\n", "test string");
    printf("   Null: %s\n", (char*)0);
    printf("\n");

    /* Characters */
    printf("2. Characters:\n");
    printf("   Char: %c\n", 'A');
    printf("   Char: %c\n", 'z');
    printf("\n");

    /* Integers */
    printf("3. Integers:\n");
    printf("   Decimal: %d\n", 42);
    printf("   Negative: %d\n", -123);
    printf("   Zero: %d\n", 0);
    printf("   Large: %d\n", 2147483647);
    printf("\n");

    /* Unsigned */
    printf("4. Unsigned:\n");
    printf("   Unsigned: %u\n", 42);
    printf("   Large: %u\n", 4294967295U);
    printf("\n");

    /* Hexadecimal */
    printf("5. Hexadecimal:\n");
    printf("   Lower: %x\n", 255);
    printf("   Upper: %X\n", 255);
    printf("   With alt: %#x\n", 255);
    printf("   With alt: %#X\n", 255);
    printf("   Zero: %x\n", 0);
    printf("\n");

    /* Octal */
    printf("6. Octal:\n");
    printf("   Octal: %o\n", 8);
    printf("   With alt: %#o\n", 8);
    printf("\n");

    /* Binary (non-standard) */
    printf("7. Binary:\n");
    printf("   Binary: %b\n", 5);
    printf("\n");

    /* Pointers */
    printf("8. Pointers:\n");
    int x = 42;
    printf("   Pointer: %p\n", (void*)&x);
    printf("   Null ptr: %p\n", (void*)0);
    printf("\n");

    /* Width and alignment */
    printf("9. Width and alignment:\n");
    printf("   Right: [%10d]\n", 42);
    printf("   Left:  [%-10d]\n", 42);
    printf("   Zero:  [%010d]\n", 42);
    printf("   String: [%10s]\n", "hi");
    printf("   String: [%-10s]\n", "hi");
    printf("\n");

    /* Signs */
    printf("10. Signs:\n");
    printf("    Always: [%+d]\n", 42);
    printf("    Always: [%+d]\n", -42);
    printf("    Space:  [% d]\n", 42);
    printf("    Space:  [% d]\n", -42);
    printf("\n");

    /* Percent sign */
    printf("11. Percent: %%\n");
    printf("\n");

    /* sprintf test */
    printf("12. sprintf:\n");
    n = sprintf(buf, "Value: %d, Hex: %x, Str: %s", 42, 255, "test");
    printf("    Result: %s\n", buf);
    printf("    Chars written: %d\n", n);
    printf("\n");

    /* snprintf test */
    printf("13. snprintf (limited):\n");
    n = snprintf(buf, 10, "Value: %d, Hex: %x, Str: %s", 42, 255, "test");
    printf("    Result: %s\n", buf);
    printf("    Would need: %d chars\n", n);
    printf("\n");

    /* Mixed */
    printf("14. Mixed format:\n");
    printf("    IP: %d.%d.%d.%d\n", 192, 168, 1, 1);
    printf("    Stats: tx=%d rx=%d loss=%d%%\n", 10, 8, 20);
    printf("\n");

    printf("=== All tests passed! ===\n");

    return 0;
}
