bits 32

global sys_print
global sys_exit
global sys_clear

SYS_PRINT equ 0
SYS_CLEAR equ 1
SYS_EXIT  equ 3

sys_print:
    mov eax, SYS_PRINT
    mov ebx, [esp + 4]
    int 0x80
    ret

sys_clear:
    mov eax, SYS_CLEAR
    int 0x80
    ret

sys_exit:
    mov eax, SYS_EXIT
    int 0x80
    ret