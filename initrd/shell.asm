; shell.asm - Simple User Space Shell for BabsonOS
bits 32
org 0x40000000

_start:
    ; Print welcome message
    mov eax, 0 ; SYS_PRINT
    mov ebx, welcome_msg
    int 0x80

.prompt:
    ; Print prompt
    mov eax, 0 ; SYS_PRINT
    mov ebx, prompt
    int 0x80

    ; Read input from user
    mov eax, 2 ; SYS_READ
    mov ebx, buffer
    mov ecx, 256
    int 0x80

    ; Check if buffer is empty (just Enter pressed)
    mov esi, buffer
    cmp byte [esi], 0
    je .prompt

    ; --- COMMAND PARSING ---

    ; check 'help'
    mov edi, cmd_help
    call strcmp
    jz .do_help

    ; check 'ls'
    mov edi, cmd_ls
    call strcmp
    jz .do_ls

    ; check 'clear'
    mov edi, cmd_clear
    call strcmp
    jz .do_clear

    ; Unknown command
    mov eax, 0 ; SYS_PRINT
    mov ebx, unknown_msg
    int 0x80
    mov eax, 0
    mov ebx, buffer
    int 0x80
    mov eax, 0
    mov ebx, newline
    int 0x80
    jmp .prompt

.do_help:
    mov eax, 0 ; SYS_PRINT
    mov ebx, help_text
    int 0x80
    jmp .prompt

.do_ls:
    mov eax, 4 ; SYS_LS
    int 0x80
    jmp .prompt

.do_clear:
    mov eax, 1 ; SYS_CLEAR
    int 0x80
    jmp .prompt

; Simple strcmp: ESI vs EDI, returns ZF if equal
strcmp:
    push esi
    push edi
.loop:
    mov al, [esi]
    mov bl, [edi]
    cmp al, bl
    jne .done
    cmp al, 0
    je .done
    inc esi
    inc edi
    jmp .loop
.done:
    pop edi
    pop esi
    ret

welcome_msg db "BabsonOS User Shell v0.1", 0x0A, 0
prompt db "> ", 0
newline db 0x0A, 0
unknown_msg db "Unknown command: ", 0
cmd_help db "help", 0
cmd_ls db "ls", 0
cmd_clear db "clear", 0
help_text db "Available commands: help, ls, clear", 0x0A, 0
buffer times 256 db 0
