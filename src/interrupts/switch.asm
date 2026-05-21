global irq0_handler_stub
extern schedule

irq0_handler_stub:
    pusha                    ; Push EDI, ESI, EBP, ESP, EBX, EDX, ECX, EAX

    ; (Optional: handle your PIC EOI signals here or keep it in C)
    ; Send EOI to PIC
    mov al, 0x20
    out 0x20, al

    ; Call scheduler passing current ESP as the parameter
    push esp                 
    call schedule
    mov esp, eax             ; The scheduler returns the NEW task's ESP!

    popa                     ; Restore registers for the incoming task
    iret                     ; Pops EIP, CS, EFLAGS, ESP, SS atomically!