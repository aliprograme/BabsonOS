bits 32
org 0x00400000

_start:
    ; print boot message
    mov eax, 0 ; SYS_PRINT
    mov ebx, init_msg
    int 0x80

.restart_shell:
    ; launch shell
    mov eax, 11 ; SYS_EXEC
    mov ebx, shell_name
    int 0x80
    mov [shell_pid], eax

    mov eax, 0 ; SYS_PRINT
    mov ebx, shell_start_msg
    int 0x80

.wait_loop:
    ; Check if shell is still alive using SYS_FIND_PID.
    mov eax, 14 ; SYS_FIND_PID
    mov ebx, [shell_pid]
    int 0x80
    
    test eax, eax
    jz .shell_died ; If eax is 0, shell died

    ; Yield CPU to other tasks to prevent hogging
    mov eax, 15 ; SYS_YIELD
    int 0x80
    
    ; Small delay loop to prevent aggressive polling
    mov ecx, 100000
.delay:
    dec ecx
    jnz .delay

    jmp .wait_loop

.shell_died:
    mov eax, 0 ; SYS_PRINT
    mov ebx, shell_died_msg
    int 0x80
    
    ; Small delay before restarting
    mov ecx, 500000
.restart_delay:
    dec ecx
    jnz .restart_delay

    jmp .restart_shell

init_msg db "[INIT]: BabsonOS PID 1 (systemd-style) started successfully", 0x0A, 0
shell_name db "/tarfs/shell.bin", 0
shell_start_msg db "[INIT]: Shell started", 0x0A, 0
shell_died_msg db "[INIT]: Shell exited, restarting...", 0x0A, 0
shell_pid dd 0
