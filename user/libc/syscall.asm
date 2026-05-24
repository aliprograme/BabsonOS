bits 32

global sys_print
global sys_clear
global sys_exit

global sys_read
global sys_exec
global sys_find_pid
global sys_yield

global sys_open
global sys_close
global sys_write
global sys_read_vfs

; -------------------------
; syscall numbers
; -------------------------
SYS_PRINT      equ 0
SYS_CLEAR      equ 1
SYS_READ       equ 2
SYS_EXIT       equ 3
SYS_OPEN       equ 17
SYS_CLOSE      equ 18
SYS_WRITE      equ 19
SYS_READ_VFS   equ 20
SYS_EXEC       equ 11
SYS_FIND_PID   equ 14
SYS_YIELD      equ 15

; -------------------------
; sys_print(const char*)
; -------------------------
sys_print:
    mov eax, SYS_PRINT
    mov ebx, [esp + 4]
    int 0x80
    ret

; -------------------------
; sys_clear()
; -------------------------
sys_clear:
    mov eax, SYS_CLEAR
    int 0x80
    ret

; -------------------------
; sys_exit()
; -------------------------
sys_exit:
    mov eax, SYS_EXIT
    int 0x80
    ret

; -------------------------
; sys_read(char* buf, int size)
; -------------------------
sys_read:
    mov eax, SYS_READ
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    int 0x80
    ret

; -------------------------
; sys_exec(const char*)
; -------------------------
sys_exec:
    mov eax, SYS_EXEC
    mov ebx, [esp + 4]
    int 0x80
    ret

; -------------------------
; sys_find_pid(int pid)
; -------------------------
sys_find_pid:
    mov eax, SYS_FIND_PID
    mov ebx, [esp + 4]
    int 0x80
    ret

; -------------------------
; sys_yield()
; -------------------------
sys_yield:
    mov eax, SYS_YIELD
    int 0x80
    ret

; -------------------------
; sys_open(path, flags)
; -------------------------
sys_open:
    mov eax, SYS_OPEN
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    int 0x80
    ret

; -------------------------
; sys_close(fd)
; -------------------------
sys_close:
    mov eax, SYS_CLOSE
    mov ebx, [esp + 4]
    int 0x80
    ret

; -------------------------
; sys_write(fd, buf, size)
; -------------------------
sys_write:
    mov eax, SYS_WRITE
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret

; -------------------------
; sys_read_vfs(fd, buf, size)
; -------------------------
sys_read_vfs:
    mov eax, SYS_READ_VFS
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret