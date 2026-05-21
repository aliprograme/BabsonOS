[BITS 16]
[ORG 0x7c00]

; --- Constants ---
CODE_OFFSET       equ 0x08
DATA_OFFSET       equ 0x10
KERNEL_LOAD_ADDR  equ 0x1000   ; Temporary buffer in low memory
KERNEL_START_ADDR equ 0x100000 ; Final destination (1MB mark)
KERNEL_SECTORS    equ 18      ; Load 9KB (1 track). Increase if kernel grows!
KERNEL_SIZE       equ KERNEL_SECTORS * 512

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7c00
    sti
    
    mov [boot_drive], dl    ; BIOS stores boot drive in DL

    ; --- Enable A20 Line ---
    in al, 0x92
    or al, 2
    out 0x92, al

    ; --- Reset Disk System ---
    xor ah, ah              ; INT 13, AH=0: Reset Disk
    mov dl, [boot_drive]
    int 0x13
    jc disk_read_error

    ; --- Load Kernel from Disk ---
    mov bx, KERNEL_LOAD_ADDR ; ES:BX is the buffer pointer
    mov ah, 0x02            ; INT 13, AH=02: Read Sectors
    mov al, KERNEL_SECTORS  ; Number of sectors
    mov ch, 0x00            ; Cylinder 0
    mov dh, 0x00            ; Head 0
    mov cl, 0x02            ; Sector 2 (Sector 1 is the bootloader)
    mov dl, [boot_drive]
    int 0x13
    jc disk_read_error
    cmp al, KERNEL_SECTORS  ; Verify all sectors were read
    jne disk_read_error

    ; --- Transition to Protected Mode ---
    cli
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp CODE_OFFSET:PModeMain   ; Far jump to clear pipeline

disk_read_error:
    ; Optional: Print 'E' to screen to signal error
    mov ax, 0x0e45
    int 0x10
    hlt
    jmp $

; --- GDT Definition ---
gdt_start:
    dq 0x0                      ; Null descriptor

    ; Code Segment: base=0, limit=4GB, flags=0xCF, access=0x9A
    dw 0xFFFF                   ; Limit (bits 0-15)
    dw 0x0000                   ; Base (bits 0-15)
    db 0x00                     ; Base (bits 16-23)
    db 10011010b                ; Access: Present, Ring 0, Exec/Read
    db 11001111b                ; Flags: Granularity (4KB), 32-bit, Limit(16-19)
    db 0x00                     ; Base (bits 24-31)

    ; Data Segment: base=0, limit=4GB, flags=0xCF, access=0x92
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 10010010b                ; Access: Present, Ring 0, Read/Write
    db 11001111b
    db 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start

boot_drive: db 0

[BITS 32]
PModeMain:
    ; Setup segment registers for 32-bit mode
    mov ax, DATA_OFFSET
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    
    ; Setup stack
    mov ebp, 0x90000
    mov esp, ebp
    
    ; --- Move Kernel to 1MB ---
    cld                         ; Ensure direction is forward
    mov esi, KERNEL_LOAD_ADDR   ; Source
    mov edi, KERNEL_START_ADDR  ; Destination
    mov ecx, KERNEL_SIZE / 4    ; Number of double-words (4 bytes each)
    rep movsd                   ; Fast move 32-bits at a time
    
    ; Jump to your C entry point
    jmp CODE_OFFSET:KERNEL_START_ADDR

; --- Boot Sector Padding ---
times 510 - ($ - $$) db 0
dw 0xAA55