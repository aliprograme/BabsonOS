ENTRY(ld_start)

SECTIONS
{
    /* Anchor at 0x0 to ensure relative offsets in PT_LOAD segments */
    . = 0x0;

    .text : ALIGN(4K)
    {
        *(.text*)
    }

    .rodata : ALIGN(4K)
    {
        *(.rodata*)
    }

    .data : ALIGN(4K)
    {
        *(.data*)
    }

    .bss : ALIGN(4K)
    {
        *(.bss*)
        *(COMMON)
    }
}