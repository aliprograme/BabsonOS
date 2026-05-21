; test.asm - Compile with: nasm -f bin test.asm -o test.bin
bits 32

_start:
    ; Set up registers for your vector 128 system call
    mov eax, 0          ; SYS_PRINT
    mov ebx, msg        ; Pointer to string data
    int 0x80            ; Invoke system call

.loop:
    jmp .loop           ; Loop infinitely so the task spins smoothly

msg: db "Success! Hello from your independently running binary program!", 0x0A, 0