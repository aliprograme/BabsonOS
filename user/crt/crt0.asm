bits 32

extern main
extern sys_exit

global _start

section .text

_start:
    ; Stack structure:
    ; [ESP]    = argc
    ; [ESP+4]  = argv
    
    pop eax        ; argc
    pop ecx        ; argv
    
    push ecx       ; Push argv as 2nd arg to main
    push eax       ; Push argc as 1st arg to main
    
    call main
    add esp, 8

    push eax       ; Status code from main
    call sys_exit