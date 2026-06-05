ENTRY(_start)

SECTIONS
{
    . = 0x00400000 + SIZEOF_HEADERS;

    .text : ALIGN(4K) {
        *(.text*)
    }

    .rodata : ALIGN(4K) {
        *(.rodata*)
    }

    .interp : { *(.interp) }
    .dynsym : { *(.dynsym) }
    .dynstr : { *(.dynstr) }
    .hash   : { *(.hash) }
    .rel.dyn : { *(.rel*) }
    .got    : { *(.got*) }
    .dynamic : { *(.dynamic) }

    .data : ALIGN(4K) {
        *(.data*)
    }

    .bss : ALIGN(4K) {
        *(.bss*)
        *(COMMON)
    }
}
