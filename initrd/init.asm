; init.asm - The very first user-space process
bits 32
org 0x40000000         ; Maps to our user code execution address space

_start:
    ; Invoke your SYS_PRINT system call from Ring 3!
    mov eax, 0          
    mov ebx, init_msg   
    int 0x80            

.loop:
    jmp .loop           ; Sit back and let the scheduler manage tasks

init_msg: db "Welcome to BabsonOS! [PID 1: /sbin/init] running safely in User Space (Ring 3).", 0x0A, 0
