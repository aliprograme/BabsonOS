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
global sys_kbhit
global sys_get_ticks
global sys_thread_create
global sys_thread_exit
global sys_mutex_create
global sys_mutex_lock
global sys_mutex_unlock
global sys_mutex_destroy

global sys_open
global sys_close
global sys_write
global sys_read_vfs
global sys_fork
global sys_readdir
global sys_dup2
global sys_pipe
global sys_sbrk
global sys_mkdir
global sys_touch
global sys_create
global sys_mount
global sys_umount 
global sys_mmap
global sys_lseek
global sys_socket
global sys_connect
global sys_send
global sys_recv
global sys_bind
global sys_listen
global sys_dns_resolve
global sys_get_dev_size

global sys_gfx_pixel
global sys_gfx_line
global sys_gfx_rect
global sys_gfx_circle
global sys_gfx_circle_filled
global sys_gfx_rect_filled
global sys_gfx_bmp
global sys_gfx_text
global sys_gfx_rect_rounded
global sys_gfx_gradient

global sys_gfx_triangle
global sys_gfx_ellipse
global sys_gfx_arc
global sys_gfx_polygon
global sys_gfx_shadow_rect
global sys_gfx_blend_pixel
global sys_gfx_fill_screen
global sys_gfx_hline
global sys_gfx_vline

global sys_ping_send
global sys_ping_recv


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
SYS_FORK       equ 21
SYS_READDIR    equ 22
SYS_DUP2       equ 23
SYS_PIPE       equ 24
SYS_SBRK       equ 25
SYS_MKDIR      equ 26
SYS_CREATE     equ 27
SYS_MOUNT     equ 28
SYS_UMOUNT     equ 29
SYS_TOUCH      equ 30
SYS_MMAP       equ 42
SYS_LSEEK      equ 43
SYS_GET_DEV_SIZE equ 44
SYS_SOCKET      equ 31
SYS_CONNECT     equ 32
SYS_SEND        equ 33
SYS_RECV        equ 34
SYS_BIND        equ 35
SYS_LISTEN      equ 36
SYS_ACCEPT      equ 37
SYS_DNS_RESOLVE equ 38
SYS_GET_TICKS   equ 45
SYS_THREAD_CREATE equ 46
SYS_THREAD_EXIT   equ 47
SYS_MUTEX_CREATE  equ 48
SYS_MUTEX_LOCK    equ 49
SYS_MUTEX_UNLOCK  equ 50
SYS_MUTEX_DESTROY equ 51

SYS_GFX_PIXEL   equ 60
SYS_GFX_LINE    equ 61
SYS_GFX_RECT    equ 62
SYS_GFX_CIRCLE  equ 63
SYS_GFX_BMP     equ 64
SYS_GFX_TEXT    equ 65
SYS_GFX_RECT_ROUNDED equ 66
SYS_GFX_GRADIENT equ 67

SYS_GFX_TRIANGLE    equ 68
SYS_GFX_ELLIPSE     equ 69
SYS_GFX_ARC         equ 70
SYS_GFX_POLYGON     equ 71
SYS_GFX_SHADOW_RECT equ 72
SYS_GFX_BLEND_PIXEL equ 73
SYS_GFX_FILL_SCREEN equ 74
SYS_GFX_HLINE       equ 75
SYS_GFX_VLINE       equ 76

SYS_PING_SEND  equ 39
SYS_PING_RECV  equ 40
SYS_KBHIT      equ 41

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
    mov ebx, [esp + 4]   ; fd
    mov ecx, [esp + 8]   ; buffer
    mov edx, [esp + 12]  ; size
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

; ---------------- KBHIT ----------------
sys_kbhit:
    mov eax, SYS_KBHIT
    int 0x80
    ret

sys_get_ticks:
    mov eax, SYS_GET_TICKS
    int 0x80
    ret

; ---------------- THREADING ----------------
sys_thread_create:
    mov eax, SYS_THREAD_CREATE
    mov ebx, [esp + 4]   ; entry
    mov ecx, [esp + 8]   ; arg
    mov edx, [esp + 12]  ; stack_top
    int 0x80
    ret

sys_thread_exit:
    mov eax, SYS_THREAD_EXIT
    int 0x80
    ret

sys_mutex_create:
    mov eax, SYS_MUTEX_CREATE
    int 0x80
    ret

sys_mutex_lock:
    mov eax, SYS_MUTEX_LOCK
    mov ebx, [esp + 4]
    int 0x80
    ret

sys_mutex_unlock:
    mov eax, SYS_MUTEX_UNLOCK
    mov ebx, [esp + 4]
    int 0x80
    ret

sys_mutex_destroy:
    mov eax, SYS_MUTEX_DESTROY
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
    push ebx             ; Save the original EBX value (offsets shift by +4)
    mov eax, SYS_WRITE   
    mov ebx, [esp + 8]   ; Was [esp + 4], shifted due to push ebx
    mov ecx, [esp + 12]  ; Was [esp + 8]
    mov edx, [esp + 16]  ; Was [esp + 12]
    int 0x80
    pop ebx              ; Restore original EBX safely
    ret
; ---------------- READ VFS ----------------
sys_read_vfs:
    mov eax, SYS_READ_VFS
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret

; ---------------- FORK ----------------
sys_fork:
    mov eax, SYS_FORK
    int 0x80
    ret

; ---------------- READDIR ----------------
sys_readdir:
    mov eax, SYS_READDIR
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret

; ---------------- DUP2 ----------------
sys_dup2:
    mov eax, SYS_DUP2
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    int 0x80
    ret

; ---------------- PIPE ----------------
sys_pipe:
    mov eax, SYS_PIPE
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- SBRK ----------------
sys_sbrk:
    mov eax, SYS_SBRK
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- MKDIR ----------------
sys_mkdir:
    mov eax, SYS_MKDIR
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- TOUCH ----------------
sys_touch:
    mov eax, SYS_TOUCH
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- CREATE ----------------
sys_create:
    mov eax, SYS_CREATE
    mov ebx, [esp + 4]
    int 0x80
    ret

; ---------------- MOUNT ----------------
sys_mount:
    mov eax, SYS_MOUNT
    mov ebx, [esp+4]
    mov ecx, [esp+8]
    mov edx, [esp+12]
    int 0x80
    ret

; ---------------- UNMOUNT ----------------
sys_umount:
    mov eax, SYS_UMOUNT
    mov ebx, [esp+4]
    int 0x80
    ret

sys_mmap:
    mov eax, SYS_MMAP
    mov ebx, [esp + 4]   ; addr
    mov ecx, [esp + 8]   ; length
    mov edx, [esp + 12]  ; flags
    int 0x80
    ret

sys_lseek:
    mov eax, SYS_LSEEK
    mov ebx, [esp + 4]
    mov ecx, [esp + 8]
    mov edx, [esp + 12]
    int 0x80
    ret

sys_get_dev_size:
    mov eax, SYS_GET_DEV_SIZE
    mov ebx, [esp + 4]
    int 0x80
    ret

sys_socket:
    mov eax, SYS_SOCKET
    mov ebx, [esp + 4]      ; domain
    mov ecx, [esp + 8]      ; type
    mov edx, [esp + 12]     ; protocol
    int 0x80
    ret

sys_connect:
    mov eax, SYS_CONNECT
    mov ebx, [esp + 4]      ; sockfd
    mov ecx, [esp + 8]      ; dst_ip
    mov edx, [esp + 12]     ; dst_port
    int 0x80
    ret

sys_bind:
    mov eax, SYS_BIND
    mov ebx, [esp + 4]      ; sockfd
    mov ecx, [esp + 8]      ; local_port
    int 0x80
    ret

sys_listen:
    mov eax, SYS_LISTEN
    mov ebx, [esp + 4]      ; sockfd
    int 0x80
    ret

sys_send:
    mov eax, SYS_SEND
    mov ebx, [esp + 4]      ; sockfd
    mov ecx, [esp + 8]      ; data pointer
    mov edx, [esp + 12]     ; length
    int 0x80
    ret

sys_recv:
    mov eax, SYS_RECV
    mov ebx, [esp + 4]      ; sockfd
    mov ecx, [esp + 8]      ; buffer pointer
    mov edx, [esp + 12]     ; max_len
    int 0x80
    ret

sys_dns_resolve:
    mov eax, SYS_DNS_RESOLVE
    mov ebx, [esp + 4]      ; hostname pointer
    mov ecx, [esp + 8]      ; out_ip pointer
    int 0x80
    ret

; ---------------- GFX PIXEL ----------------
sys_gfx_pixel:
    mov eax, SYS_GFX_PIXEL
    mov ebx, [esp + 4]  ; x
    mov ecx, [esp + 8]  ; y
    mov edx, [esp + 12] ; color
    int 0x80
    ret

; ---------------- GFX LINE ----------------
sys_gfx_line:
    mov eax, SYS_GFX_LINE
    lea ebx, [esp + 4]  ; Address of struct on stack {x0, y0, x1, y1, color}
    int 0x80
    ret

; ---------------- GFX RECT ----------------
sys_gfx_rect:
    mov eax, SYS_GFX_RECT
    lea ebx, [esp + 4]  ; Address of struct on stack {x, y, w, h, color, filled}
    int 0x80
    ret

; ---------------- GFX RECT FILLED ----------------
sys_gfx_rect_filled:
    mov eax, SYS_GFX_RECT
    lea ebx, [esp + 4]  ; Address of struct on stack {x, y, w, h, color, filled=1}
    mov dword [ebx + 20], 1  ; Set filled = 1 (offset 20 = 5 ints * 4 bytes)
    int 0x80
    ret

; ---------------- GFX CIRCLE ----------------
sys_gfx_circle:
    mov eax, SYS_GFX_CIRCLE
    lea ebx, [esp + 4]  ; Address of struct on stack {x0, y0, radius, color, filled}
    int 0x80
    ret

; ---------------- GFX CIRCLE FILLED ----------------
sys_gfx_circle_filled:
    mov eax, SYS_GFX_CIRCLE
    lea ebx, [esp + 4]  ; Address of struct on stack {x0, y0, radius, color, filled=1}
    mov dword [ebx + 16], 1  ; Set filled = 1 (offset 16 = 4 ints * 4 bytes)
    int 0x80
    ret

; ---------------- GFX BMP ----------------
sys_gfx_bmp:
    mov eax, SYS_GFX_BMP
    mov ebx, [esp + 4]  ; filename
    mov ecx, [esp + 8]  ; x
    mov edx, [esp + 12] ; y
    int 0x80
    ret

; ---------------- GFX TEXT ----------------
sys_gfx_text:
    mov eax, SYS_GFX_TEXT
    mov ebx, [esp + 4]  ; x
    mov ecx, [esp + 8]  ; y
    mov edx, [esp + 12] ; str
    mov esi, [esp + 16] ; color
    int 0x80
    ret

; ---------------- GFX ADVANCED ----------------
sys_gfx_rect_rounded:
    mov eax, SYS_GFX_RECT_ROUNDED
    lea ebx, [esp + 4]  ; Pointer to arg structure on stack
    int 0x80
    ret

; ── sys_gfx_triangle(x0,y0,x1,y1,x2,y2, color, filled) ─────────────
; Args are packed as a struct on the caller's stack starting at [esp+4].
sys_gfx_triangle:
    mov  eax, SYS_GFX_TRIANGLE
    lea  ebx, [esp + 4]
    int  0x80
    ret

; ── sys_gfx_ellipse(cx,cy,rx,ry, color, filled) ─────────────────────
sys_gfx_ellipse:
    mov  eax, SYS_GFX_ELLIPSE
    lea  ebx, [esp + 4]
    int  0x80
    ret

; ── sys_gfx_arc(cx,cy,r, start_deg, end_deg, thickness, color) ──────
sys_gfx_arc:
    mov  eax, SYS_GFX_ARC
    lea  ebx, [esp + 4]
    int  0x80
    ret

; ── sys_gfx_polygon(pts_ptr, n, color, filled) ──────────────────────
; The kernel expects a struct { int n; color_t color; int filled; int pts[64]; }
; pointed to by ebx.  The userland wrapper must BUILD that struct first
; (see the C helper below in the header comment) then call this stub.
sys_gfx_polygon:
    mov  eax, SYS_GFX_POLYGON
    lea  ebx, [esp + 4]
    int  0x80
    ret

; ── sys_gfx_shadow_rect(x,y,w,h, shadow_off, shadow_color) ──────────
sys_gfx_shadow_rect:
    mov  eax, SYS_GFX_SHADOW_RECT
    lea  ebx, [esp + 4]
    int  0x80
    ret

; ── sys_gfx_blend_pixel(x, y, color, alpha) ─────────────────────────
sys_gfx_blend_pixel:
    mov  eax, SYS_GFX_BLEND_PIXEL
    mov  ebx, [esp + 4]   ; x
    mov  ecx, [esp + 8]   ; y
    mov  edx, [esp + 12]  ; color
    mov  esi, [esp + 16]  ; alpha (low byte used)
    int  0x80
    ret

; ── sys_gfx_fill_screen(color) ──────────────────────────────────────
sys_gfx_fill_screen:
    mov  eax, SYS_GFX_FILL_SCREEN
    mov  ebx, [esp + 4]   ; color
    int  0x80
    ret

; ── sys_gfx_hline(x, y, len, color) ────────────────────────────────
sys_gfx_hline:
    mov  eax, SYS_GFX_HLINE
    mov  ebx, [esp + 4]   ; x
    mov  ecx, [esp + 8]   ; y
    mov  edx, [esp + 12]  ; len
    mov  esi, [esp + 16]  ; color
    int  0x80
    ret

; ── sys_gfx_vline(x, y, len, color) ────────────────────────────────
sys_gfx_vline:
    mov  eax, SYS_GFX_VLINE
    mov  ebx, [esp + 4]   ; x
    mov  ecx, [esp + 8]   ; y
    mov  edx, [esp + 12]  ; len
    mov  esi, [esp + 16]  ; color
    int  0x80
    ret


sys_gfx_gradient:
    mov eax, SYS_GFX_GRADIENT
    lea ebx, [esp + 4]  ; Pointer to arg structure on stack
    int 0x80
    ret

; ---------------- PING SEND ----------------
sys_ping_send:
    mov eax, SYS_PING_SEND
    mov ebx, [esp + 4]      ; dst_ip
    mov ecx, [esp + 8]      ; id
    mov edx, [esp + 12]     ; sequence
    mov esi, [esp + 16]     ; payload pointer
    mov edi, [esp + 20]     ; payload_len
    int 0x80
    ret

; ---------------- PING RECV ----------------
sys_ping_recv:
    mov eax, SYS_PING_RECV
    mov ebx, [esp + 4]      ; id
    mov ecx, [esp + 8]      ; sequence
    mov edx, [esp + 12]     ; reply struct pointer
    mov esi, [esp + 16]     ; timeout_ms
    int 0x80
    ret