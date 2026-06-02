; =============================================================================
;  MULTIBOOT HEADER & BOOT ENTRY POINT
; =============================================================================
; This file implements the early x86 assembly bootstrap for a higher-half
; kernel. It is compliant with the Multiboot 1 specification (GRUB).
;
; Key Concepts:
;   - Higher-Half Kernel: The kernel is linked to run at 0xC0000000+ but
;     GRUB loads it at 0x00100000 (physical). We identity-map the first 4 MiB
;     so boot code works, then jump to the higher-half virtual addresses.
;   - 4 MiB Pages: Uses Page Size Extension (PSE) to reduce TLB pressure.
; =============================================================================

; --- Multiboot Flag Constants ------------------------------------------------

; MBOOT_PAGE_ALIGN (bit 0): Ask the bootloader to page-align modules.
MBOOT_PAGE_ALIGN    EQU 1 << 0

; MBOOT_MEM_INFO (bit 1): Request memory map from the bootloader.
MBOOT_MEM_INFO      EQU 1 << 1

; MBOOT_USE_GFX (bit 2): Request graphics mode.
MBOOT_USE_GFX       EQU 1 << 2

; Combine flags: 0x00000007 (Page Align + Mem Info + Graphics).
MBOOT_FLAGS         EQU MBOOT_PAGE_ALIGN | MBOOT_MEM_INFO | MBOOT_USE_GFX

; Multiboot magic number. Bootloader looks for this at the very start.
MBOOT_MAGIC         EQU 0x1BADB002

; Checksum: must be -(magic + flags) so that (magic + flags + checksum) == 0.
; The EQU directive computes this at assembly time.
MBOOT_CHECKSUM      EQU -(MBOOT_MAGIC + MBOOT_FLAGS)

; =============================================================================
; SECTION .multiboot
; =============================================================================
; The Multiboot header must appear within the first 8 KiB of the kernel image,
; ideally at the very beginning (offset 0), and be 4-byte aligned.
; =============================================================================
section .multiboot
ALIGN 4
    DD MBOOT_MAGIC          ; [0x00] Multiboot magic number (required)
    DD MBOOT_FLAGS          ; [0x04] Feature request flags (required)
    DD MBOOT_CHECKSUM       ; [0x08] Negative checksum (required)

    ; The following fields are part of the "address info" optional header,
    ; used if bit 16 of flags is set (AOUT_KLUDGE). Since that bit is clear,
    ; GRUB ignores these, but we reserve them as zero for safety.
    DD 0                    ; [0x0C] header_addr
    DD 0                    ; [0x10] load_addr
    DD 0                    ; [0x14] load_end_addr
    DD 0                    ; [0x18] bss_end_addr
    DD 0                    ; [0x1C] entry_addr

    ; Video mode fields. Only meaningful if bit 2 (MBOOT_USE_GFX) is set.
    ; Since it is 0, GRUB ignores these, but they do no harm.
    DD 0                    ; [0x20] mode_type (0 = linear graphics)
    DD 800                  ; [0x24] width (pixels)
    DD 600                  ; [0x28] height (pixels)
    DD 32                   ; [0x2C] depth (bits per pixel)

; =============================================================================
; SECTION .bss
; =============================================================================
; Uninitialized data section. The stack lives here. We reserve 128 KiB
; (16384 * 8 bytes) and align to a 16-byte boundary for SSE compatibility.
; =============================================================================
SECTION .bss
ALIGN 16
stack_bottom:
    RESB 16384 * 8          ; Reserve 131,072 bytes (128 KiB) for stack
stack_top:                  ; Label points to the HIGHEST address of the stack.
                            ; x86 stacks grow DOWNWARD, so ESP starts here.

; =============================================================================
; SECTION .boot
; =============================================================================
; This code runs in the identity-mapped lower half immediately after GRUB
; jumps to us. We are still in 32-bit protected mode, paging OFF, interrupts
; should remain disabled per Multiboot spec.
; =============================================================================
section .boot

; Export the entry symbol so the linker can place it at the image start.
global _start

_start:
    ; -------------------------------------------------------------------------
    ; LOAD PAGE DIRECTORY BASE ADDRESS INTO CR3
    ; -------------------------------------------------------------------------
    ; 'initial_page_dir' is linked in the higher half (0xC0xxxxxx), but
    ; GRUB loaded us at physical addresses. We must subtract the higher-half
    ; offset to get the PHYSICAL address of the page directory.
    ; The expression is computed at assembly time.
    MOV ecx, (initial_page_dir - 0xC0000000)
    MOV cr3, ecx            ; CR3 holds the PHYSICAL base of the page directory

    ; -------------------------------------------------------------------------
    ; ENABLE PAGE SIZE EXTENSION (PSE) IN CR4
    ; -------------------------------------------------------------------------
    ; Bit 4 (0x10) of CR4 is PSE. This allows us to use 4 MiB "superpages"
    ; in the page directory instead of requiring a two-level page table.
    MOV ecx, cr4            ; Read current CR4 value
    OR ecx, 0x10            ; Set bit 4 (Page Size Extension)
    MOV cr4, ecx            ; Write back to CR4

    ; -------------------------------------------------------------------------
    ; ENABLE PAGING IN CR0
    ; -------------------------------------------------------------------------
    ; Bit 31 (0x80000000) of CR0 is the PG (Paging) bit. Setting it enables
    ; translation from virtual to physical addresses via the page tables.
    MOV ecx, cr0            ; Read current CR0 value
    OR ecx, 0x80000000      ; Set bit 31 (Paging Enable)
    MOV cr0, ecx            ; Write back to CR0

    ; -------------------------------------------------------------------------
    ; FAR JUMP TO HIGHER HALF
    ; -------------------------------------------------------------------------
    ; Immediately after enabling paging, the CPU translates addresses.
    ; We jump to 'higher_half' which is linked at 0xC0000000+.
    ; This is a "higher half jump" that leaves the identity-mapped world.
    JMP higher_half

; =============================================================================
; SECTION .text
; =============================================================================
; From this point onward, ALL code and data addresses are virtual addresses
; in the higher half (0xC0000000 and above). The identity mapping still exists
; so lower-half addresses work too, but the kernel should not rely on that.
; =============================================================================
section .text
higher_half:
    ; -------------------------------------------------------------------------
    ; SET UP THE KERNEL STACK
    ; -------------------------------------------------------------------------
    ; ESP must point to valid writable memory before any CALL/PUSH.
    ; We point it to the top of our reserved BSS stack.
    MOV esp, stack_top

    ; -------------------------------------------------------------------------
    ; PRESERVE MULTIBOOT INFO
    ; -------------------------------------------------------------------------
    ; GRUB passes magic value in EAX and info struct pointer in EBX.
    ; These are PHYSICAL addresses. We push both so C code can inspect them.
    ; The C entry point will convert bootInfo to virtual address.
    PUSH ebx                ; PHYSICAL pointer to multiboot info struct
    PUSH eax                ; Multiboot magic (should be 0x2BADB002)

    ; -------------------------------------------------------------------------
    ; SET UP FRAME POINTER FOR STACK TRACES
    ; -------------------------------------------------------------------------
    ; EBP = 0 marks the end of the kernel call stack for debuggers.
    XOR ebp, ebp

    ; -------------------------------------------------------------------------
    ; CALL THE KERNEL MAIN FUNCTION (C ENTRY POINT)
    ; -------------------------------------------------------------------------
    extern kernel_main      ; Declares that kernel_main is defined elsewhere
    CALL kernel_main        ; Transfer control to the C kernel. Never returns.

; =============================================================================
; HALT FALLBACK
; =============================================================================
; If kernel_main somehow returns, we permanently halt the CPU.
; 'cli' disables interrupts; 'hlt' stops execution until the next interrupt.
; Since interrupts are off, this is an infinite sleep.
; =============================================================================
halt:
    hlt                     ; Halt processor until next interrupt
    JMP halt                ; Jump back in case a non-maskable interrupt wakes us

; =============================================================================
; SECTION .data
; =============================================================================
; The initial page directory. Must be 4 KiB aligned because CR3 requires it.
; =============================================================================
section .data
align 4096

; Export the symbol so C code and the linker can reference it.
global initial_page_dir

initial_page_dir:
    ; -------------------------------------------------------------------------
    ; IDENTITY MAP: FIRST 4 MiB (Page Directory Entry 0)
    ; -------------------------------------------------------------------------
    ; Entry 0 maps virtual 0x00000000-0x003FFFFF to physical 0x00000000-0x003FFFFF.
    ; This is required because the CPU fetches the NEXT instruction via EIP,
    ; and immediately after enabling paging, EIP is still a low address.
    ;
    ; Flags: 10000011b
    ;   bit 0 (P)  = 1 : Present
    ;   bit 1 (R/W)= 1 : Read/Write
    ;   bit 7 (PS) = 1 : Page Size (4 MiB page, PSE must be enabled in CR4)
    DD 10000011b

    ; Entries 1 through 767 are zero (not present).
    ; These cover virtual addresses 0x00400000 through 0xBFFFFFFF.
    ; In a higher-half kernel, the lower 3 GiB are user space.
    TIMES 768-1 DD 0

    ; -------------------------------------------------------------------------
    ; HIGHER-HALF MAP: 0xC0000000+ (Page Directory Entries 768+)
    ; -------------------------------------------------------------------------
    ; Entry 768 maps virtual 0xC0000000-0xC03FFFFF to physical 0x00000000-0x003FFFFF.
    ; Entry 769 maps virtual 0xC0400000-0xC07FFFFF to physical 0x00400000-0x007FFFFF.
    ; And so on. This lets the kernel code (linked at 0xC0000000+) run as if
    ; it were at low physical addresses.
    DD (0 << 22) | 10000011b   ; PDE 768: phys 0 MiB  -> virt 0xC0000000
    DD (1 << 22) | 10000011b   ; PDE 769: phys 4 MiB  -> virt 0xC0400000
    DD (2 << 22) | 10000011b   ; PDE 770: phys 8 MiB  -> virt 0xC0800000
    DD (3 << 22) | 10000011b   ; PDE 771: phys 12 MiB -> virt 0xC0C00000

    ; Remaining entries (772-1023) are unmapped for now.
    ; If your kernel exceeds 16 MiB, you must add more entries here or
    ; implement runtime page-table management.
    TIMES 256-4 DD 0
