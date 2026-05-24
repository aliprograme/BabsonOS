global idt_flush
idt_flush:
    MOV eax, [esp+4]
    LIDT [eax]
    STI
    RET

%macro ISR_NOERRCODE 1
    global isr%1
    isr%1:
        CLI
        PUSH LONG 0
        PUSH LONG %1
        JMP isr_common_stub
%endmacro

%macro ISR_ERRCODE 1
    global isr%1
    isr%1:
        CLI
        PUSH LONG %1
        JMP isr_common_stub
%endmacro

%macro IRQ 2
    global irq%1
    irq%1:
        CLI
        PUSH LONG 0
        PUSH LONG %2
        JMP irq_common_stub
%endmacro

ISR_NOERRCODE 0
ISR_NOERRCODE 1
ISR_NOERRCODE 2
ISR_NOERRCODE 3
ISR_NOERRCODE 4
ISR_NOERRCODE 5
ISR_NOERRCODE 6
ISR_NOERRCODE 7

ISR_ERRCODE 8
ISR_NOERRCODE 9 
ISR_ERRCODE 10
ISR_ERRCODE 11
ISR_ERRCODE 12
ISR_ERRCODE 13
ISR_ERRCODE 14
ISR_NOERRCODE 15
ISR_NOERRCODE 16
ISR_NOERRCODE 17
ISR_NOERRCODE 18
ISR_NOERRCODE 19
ISR_NOERRCODE 20
ISR_NOERRCODE 21
ISR_NOERRCODE 22
ISR_NOERRCODE 23
ISR_NOERRCODE 24
ISR_NOERRCODE 25
ISR_NOERRCODE 26
ISR_NOERRCODE 27
ISR_NOERRCODE 28
ISR_NOERRCODE 29
ISR_NOERRCODE 30
ISR_NOERRCODE 31
ISR_NOERRCODE 128
ISR_NOERRCODE 177

IRQ 0, 32
IRQ   1,    33
IRQ   2,    34
IRQ   3,    35
IRQ   4,    36
IRQ   5,    37
IRQ   6,    38
IRQ   7,    39
IRQ   8,    40
IRQ   9,    41
IRQ  10,    42
IRQ  11,    43
IRQ  12,    44
IRQ  13,    45
IRQ  14,    46
IRQ  15,    47


extern isr_handler
isr_common_stub:
    pusha                    ; Pushes edi, esi, ebp, esp, ebx, edx, ecx, eax.
    mov eax, ds
    push eax                 ; Save DS

    mov ax, 0x10             ; Load Kernel Data Segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp                 ; Pass pointer to stack frame configuration
    call isr_handler
    
    ; --- THE SYSCALL/MULTITASKING FIX ---
    ; Just like irq_handler, we make sure we don't drop context 
    ; when task switching is running concurrently.
    mov esp, eax              

    pop eax                  ; Restore DS
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa                     ; Restore general purpose registers
    add esp, 8               ; Clean up error code and int_no
    sti
    iret                     ; Return to execution safely

extern irq_handler
irq_common_stub:
    pusha                    ; Pushes edi, esi, ebp, esp, ebx, edx, ecx, eax
    mov eax, ds
    push eax                 ; Save DS

    mov ax, 0x10             ; Load Kernel Data Segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp                 ; Pass pointer to stack frame configuration
    call irq_handler
    
    ; --- THE MULTITASKING FIX ---
    ; irq_handler returns the target task's stack pointer in EAX.
    ; We switch our stack pointer to point to it right here!
    mov esp, eax             

    pop eax                  ; Now this pops the DS of the INCOMING task
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa                     ; Restore general purpose registers for the new task
    add esp, 8               ; Clean up error code and int_no
    sti
    iret                     ; Launch/Resume the task!