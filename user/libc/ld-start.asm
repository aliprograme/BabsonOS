bits 32

global ld_start
extern ld_main

section .text

ld_start:
    ; At entry, ESP points to argc.
    ; We pass ESP as the first argument to ld_main.
    push esp
    call ld_main
    
    ; We should never get here
    hlt
