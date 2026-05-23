; shell.asm - Simple User Space Shell for BabsonOS
bits 32
org 0x00400000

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

    ; check 'ps'
    mov edi, cmd_ps
    call strcmp
    jz .do_ps

    ; check 'uptime'
    mov edi, cmd_uptime
    call strcmp
    jz .do_uptime

    ; check 'free'
    mov edi, cmd_free
    call strcmp
    jz .do_free

    ; check 'reboot'
    mov edi, cmd_reboot
    call strcmp
    jz .do_reboot

    ; check 'cat'
    mov esi, buffer
    cmp byte [esi], 'c'
    jne .not_cat
    cmp byte [esi+1], 'a'
    jne .not_cat
    cmp byte [esi+2], 't'
    jne .not_cat
    cmp byte [esi+3], ' '
    jne .not_cat
    add esi, 4
    jmp .do_cat
.not_cat:

    ; check 'kill'
    mov esi, buffer
    cmp byte [esi], 'k'
    jne .not_kill
    cmp byte [esi+1], 'i'
    jne .not_kill
    cmp byte [esi+2], 'l'
    jne .not_kill
    cmp byte [esi+3], 'l'
    jne .not_kill
    cmp byte [esi+4], ' '
    jne .not_kill
    add esi, 5
    jmp .do_kill
.not_kill:

    ; check 'exec'
    mov esi, buffer
    cmp byte [esi], 'e'
    jne .not_exec
    cmp byte [esi+1], 'x'
    jne .not_exec
    cmp byte [esi+2], 'e'
    jne .not_exec
    cmp byte [esi+3], 'c'
    jne .not_exec
    cmp byte [esi+4], ' '
    jne .not_exec
    add esi, 5
    jmp .do_exec
.not_exec:

    ; check 'heap'
    mov edi, cmd_heap
    call strcmp
    jz .do_heap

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

;.do_help:
    ;mov eax, 0 ; SYS_PRINT
    ;mov ebx, help_text
    ;int 0x80
    ;jmp .prompt

.do_help:
    call .print_cmd
    mov eax, 13 ; SYS_HELP
    int 0x80
    jmp .prompt

.do_ls:
    call .print_cmd
    mov eax, 4 ; SYS_LS
    int 0x80
    jmp .prompt

.do_ps:
    call .print_cmd
    mov eax, 6 ; SYS_PS
    int 0x80
    jmp .prompt

.do_uptime:
    call .print_cmd
    mov eax, 7 ; SYS_UPTIME
    int 0x80
    jmp .prompt

.do_reboot:
    mov eax, 8 ; SYS_REBOOT
    int 0x80
    jmp .prompt

.do_free:
    call .print_cmd
    mov eax, 9 ; SYS_FREE
    int 0x80
    jmp .prompt

.do_kill:
    call .print_cmd
    mov eax, 10 ; SYS_KILL
    mov ebx, esi ; esi points to the PID string
    int 0x80
    jmp .prompt

.do_exec:
    call .print_cmd
    mov eax, 11 ; SYS_EXEC
    mov ebx, esi ; esi points to the filename
    int 0x80
    jmp .prompt

.do_heap:
    call .print_cmd
    mov eax, 12 ; SYS_HEAP
    int 0x80
    jmp .prompt

.do_cat:
    call .print_cmd
    mov eax, 5 ; SYS_CAT
    mov ebx, esi ; esi was set to filename in parsing
    int 0x80
    jmp .prompt

.do_clear:
    mov eax, 1 ; SYS_CLEAR
    int 0x80
    jmp .prompt

.print_cmd:
    mov eax, 0      ; SYS_PRINT
    mov ebx, buffer ; print command buffer
    int 0x80

    mov eax, 0
    mov ebx, newline
    int 0x80
    ret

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
cmd_ps db "ps", 0
cmd_uptime db "uptime", 0
cmd_reboot db "reboot", 0
cmd_free db "free", 0
cmd_kill db "kill ", 0
cmd_exec db "exec ", 0
cmd_heap db "heap", 0
cmd_clear db "clear", 0
help_text db "Available: help, ls, ps, uptime, free, reboot, cat, kill, exec, heap", 0x0A, 0
buffer times 256 db 0
 db 0
