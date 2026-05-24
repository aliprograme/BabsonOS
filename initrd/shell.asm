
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
    mov esi, buffer
    cmp byte [esi], 'l'
    jne .not_ls
    cmp byte [esi+1], 's'
    jne .not_ls
    cmp byte [esi+2], 0
    je .do_ls_root
    cmp byte [esi+2], ' '
    jne .not_ls
    add esi, 3
    jmp .do_ls_arg
.not_ls:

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

.do_help:
    call .print_cmd
    mov eax, 13 ; SYS_HELP
    int 0x80
    jmp .prompt

.do_ls_root:
    call .print_cmd
    mov eax, 4 ; SYS_LS
    mov ebx, 0 ; No path, defaults to root
    int 0x80
    jmp .prompt

.do_ls_arg:
    call .print_cmd
    mov eax, 4 ; SYS_LS
    mov ebx, esi ; ebx = path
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
    
    ; Construct full path "/tarfs/<filename>"
    push esi
    mov edi, path_buffer
    mov esi, tarfs_prefix
.copy_prefix:
    mov al, [esi]
    mov [edi], al
    inc esi
    inc edi
    cmp al, 0
    jne .copy_prefix
    dec edi ; point to null terminator
    
    pop esi
.copy_filename:
    mov al, [esi]
    mov [edi], al
    inc esi
    inc edi
    cmp al, 0
    jne .copy_filename

    ; 1. OPEN
    mov eax, 17 ; SYS_OPEN
    mov ebx, path_buffer
    mov ecx, 0  ; flags (ignored for now)
    int 0x80
    
    cmp eax, -1
    je .cat_fail
    mov [fd_temp], eax

.cat_read_loop:
    ; 2. READ
    mov eax, 20 ; SYS_READ_VFS
    mov ebx, [fd_temp]
    mov ecx, read_buffer
    mov edx, 255
    int 0x80
    
    test eax, eax
    jle .cat_done
    
    ; 3. PRINT
    mov byte [read_buffer + eax], 0 ; null terminate
    mov eax, 0 ; SYS_PRINT
    mov ebx, read_buffer
    int 0x80
    jmp .cat_read_loop

.cat_done:
    ; 4. CLOSE
    mov eax, 18 ; SYS_CLOSE
    mov ebx, [fd_temp]
    int 0x80
    
    mov eax, 0 ; SYS_PRINT
    mov ebx, newline
    int 0x80
    jmp .prompt

.cat_fail:
    mov eax, 0 ; SYS_PRINT
    mov ebx, cat_err_msg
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

welcome_msg db "BabsonOS User Shell v0.1 (VFS Edition)", 0x0A, 0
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
cat_err_msg db "Error: Could not open file", 0x0A, 0
tarfs_prefix db "/tarfs/", 0
fd_temp dd 0
path_buffer times 128 db 0
read_buffer times 256 db 0
buffer times 256 db 0