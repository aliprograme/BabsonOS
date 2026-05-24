bits 32

global sys_print
global sys_clear
global sys_exit
global sys_read
global sys_ls
global sys_cat
global sys_ps
global sys_uptime
global sys_reboot
global sys_free
global sys_kill
global sys_exec
global sys_heap
global sys_help
global sys_find_pid
global sys_yield
global sys_wait

global sys_open
global sys_close
global sys_write
global sys_read_vfs

; syscall numbers
SYS_PRINT      equ 0
SYS_CLEAR      equ 1
SYS_READ       equ 2
SYS_EXIT       equ 3
SYS_LS         equ 4
SYS_CAT        equ 5
SYS_PS         equ 6
SYS_UPTIME     equ 7
SYS_REBOOT     equ 8
SYS_FREE       equ 9
SYS_KILL       equ 10
SYS_EXEC       equ 11
SYS_HEAP       equ 12
SYS_HELP       equ 13
SYS_FIND_PID   equ 14
SYS_YIELD      equ 15
SYS_WAIT       equ 16
SYS_OPEN       equ 17
SYS_CLOSE      equ 18
SYS_WRITE      equ 19
SYS_READ_VFS   equ 20

; ---------------- PRINT ----------------
sys_print:
    mov eax, SYS_PRINT
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- CLEAR ----------------
sys_clear:
    mov eax, SYS_CLEAR
    int 0x80
    ret

; ---------------- EXIT ----------------
sys_exit:
    mov eax, SYS_EXIT
    int 0x80
    ret

; ---------------- READ ----------------
sys_read:
    mov eax, SYS_READ
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    int 0x80
    ret

; ---------------- LS ----------------
sys_ls:
    mov eax, SYS_LS
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- CAT ----------------
sys_cat:
    mov eax, SYS_CAT
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- PS ----------------
sys_ps:
    mov eax, SYS_PS
    int 0x80
    ret

; ---------------- UPTIME ----------------
sys_uptime:
    mov eax, SYS_UPTIME
    int 0x80
    ret

; ---------------- REBOOT ----------------
sys_reboot:
    mov eax, SYS_REBOOT
    int 0x80
    ret

; ---------------- FREE ----------------
sys_free:
    mov eax, SYS_FREE
    int 0x80
    ret

; ---------------- KILL ----------------
sys_kill:
    mov eax, SYS_KILL
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- EXEC ----------------
sys_exec:
    mov eax, SYS_EXEC
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- HEAP ----------------
sys_heap:
    mov eax, SYS_HEAP
    int 0x80
    ret

; ---------------- HELP ----------------
sys_help:
    mov eax, SYS_HELP
    int 0x80
    ret

; ---------------- FIND PID ----------------
sys_find_pid:
    mov eax, SYS_FIND_PID
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- YIELD ----------------
sys_yield:
    mov eax, SYS_YIELD
    int 0x80
    ret

; ---------------- WAIT ----------------
sys_wait:
    mov eax, SYS_WAIT
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- OPEN ----------------
sys_open:
    mov eax, SYS_OPEN
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    int 0x80
    ret

; ---------------- CLOSE ----------------
sys_close:
    mov eax, SYS_CLOSE
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- WRITE ----------------
sys_write:
    mov eax, SYS_WRITE
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret

; ---------------- READ VFS ----------------
sys_read_vfs:
    mov eax, SYS_READ_VFS
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret