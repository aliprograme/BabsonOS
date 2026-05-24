bits 32

extern main
extern sys_exit

global _start

section .text

_start:
    call main

    call sys_exit