bits 32

global ld_start
extern ld_main

section .text

ld_start:
    ; At entry, ESP points to the stack structure: [esp] = argc
    ; Clear EBP to satisfy standard toolchain stack unwinding expectations
    xor ebp, ebp

    ; Save the original user stack pointer into EAX before altering the stack
    mov eax, esp

    ; Align the stack to a 16-byte boundary as expected by GCC/Clang compiled C code
    and esp, 0xFFFFFFF0
    
    ; Push the original, untouched stack pointer as the first argument to ld_main
    push eax
    call ld_main
    
    ; Failsafe loop if ld_main ever returns
.halt_trap:
    hlt
    jmp .halt_trap