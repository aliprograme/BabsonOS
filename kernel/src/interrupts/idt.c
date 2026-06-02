#include "idt.h"
#include "util.h"
#include "vga.h"
#include "vfs.h"
#include "task.h"
#include "timer.h"
#include "memory.h"
#include "exec.h"
#include "kmalloc.h"
#include "stdio.h"
#include "syscall.h"

idt_entry idt[256]; // IDT (256 entries)  → contains interrupt handlers
idt_ptr idtp;       // tells CPU where the IDT is in memory

extern void idt_flush();

void initIdt()
{
    idtp.limit = sizeof(idt_entry) * 256 - 1;
    idtp.base = (uint32_t)&idt;

    memset(&idt, 0, sizeof(idt_entry) * 256);

    // Step 1: ICW1 - Start initialization in cascade mode, expecting ICW4
    outPortB(0x20, 0x11); // Master PIC: Initialize, edge-triggered mode, expects ICW4
    outPortB(0xA0, 0x11); // Slave PIC:  Initialize, edge-triggered mode, expects ICW4

    // Step 2: ICW2 - Remap the interrupt vector offsets (avoids conflicts with CPU exceptions)
    outPortB(0x21, 0x20); // Master PIC: Map IRQ0-IRQ7 to CPU interrupts 0x20 - 0x27 (32-39)
    outPortB(0xA1, 0x28); // Slave PIC:  Map IRQ8-IRQ15 to CPU interrupts 0x28 - 0x2F (40-47)

    // Step 3: ICW3 - Setup cascading configuration between Master and Slave
    outPortB(0x21, 0x04); // Master PIC: Tell it that a slave PIC is connected to IRQ2 (0000 0100b)
    outPortB(0xA1, 0x02); // Slave PIC:  Tell it its cascade identity (joined to Master's IRQ2)

    // Step 4: ICW4 - Set environment mode
    outPortB(0x21, 0x01); // Master PIC: Set 8086/88 mode, normal EOI (End of Interrupt)
    outPortB(0xA1, 0x01); // Slave PIC:  Set 8086/88 mode, normal EOI

    // Step 5: OCW1 - Interrupt Masks (Interrupt Mask Register)
    outPortB(0x21, 0x00); // Master PIC: Enable all IRQs (clear all masks)
    outPortB(0xA1, 0x00); // Slave PIC:  Enable all IRQs (clear all masks)

    for (int i = 0; i < 32; i++)
        setIdtGate(i, 0, 0x08, 0x8E); // Placeholders

    setIdtGate(0, (uint32_t)isr0, 0x08, 0x8E);
    setIdtGate(1, (uint32_t)isr1, 0x08, 0x8E);
    setIdtGate(2, (uint32_t)isr2, 0x08, 0x8E);
    setIdtGate(3, (uint32_t)isr3, 0x08, 0x8E);
    setIdtGate(4, (uint32_t)isr4, 0x08, 0x8E);
    setIdtGate(5, (uint32_t)isr5, 0x08, 0x8E);
    setIdtGate(6, (uint32_t)isr6, 0x08, 0x8E);
    setIdtGate(7, (uint32_t)isr7, 0x08, 0x8E);
    setIdtGate(8, (uint32_t)isr8, 0x08, 0x8E);
    setIdtGate(9, (uint32_t)isr9, 0x08, 0x8E);
    setIdtGate(10, (uint32_t)isr10, 0x08, 0x8E);
    setIdtGate(11, (uint32_t)isr11, 0x08, 0x8E);
    setIdtGate(12, (uint32_t)isr12, 0x08, 0x8E);
    setIdtGate(13, (uint32_t)isr13, 0x08, 0x8E);
    setIdtGate(14, (uint32_t)isr14, 0x08, 0x8E);
    setIdtGate(15, (uint32_t)isr15, 0x08, 0x8E);
    setIdtGate(16, (uint32_t)isr16, 0x08, 0x8E);
    setIdtGate(17, (uint32_t)isr17, 0x08, 0x8E);
    setIdtGate(18, (uint32_t)isr18, 0x08, 0x8E);
    setIdtGate(19, (uint32_t)isr19, 0x08, 0x8E);
    setIdtGate(20, (uint32_t)isr20, 0x08, 0x8E);
    setIdtGate(21, (uint32_t)isr21, 0x08, 0x8E);
    setIdtGate(22, (uint32_t)isr22, 0x08, 0x8E);
    setIdtGate(23, (uint32_t)isr23, 0x08, 0x8E);
    setIdtGate(24, (uint32_t)isr24, 0x08, 0x8E);
    setIdtGate(25, (uint32_t)isr25, 0x08, 0x8E);
    setIdtGate(26, (uint32_t)isr26, 0x08, 0x8E);
    setIdtGate(27, (uint32_t)isr27, 0x08, 0x8E);
    setIdtGate(28, (uint32_t)isr28, 0x08, 0x8E);
    setIdtGate(29, (uint32_t)isr29, 0x08, 0x8E);
    setIdtGate(30, (uint32_t)isr30, 0x08, 0x8E);
    setIdtGate(31, (uint32_t)isr31, 0x08, 0x8E);

    setIdtGate(32, (uint32_t)irq0, 0x08, 0x8E);
    setIdtGate(33, (uint32_t)irq1, 0x08, 0x8E);
    setIdtGate(34, (uint32_t)irq2, 0x08, 0x8E);
    setIdtGate(35, (uint32_t)irq3, 0x08, 0x8E);
    setIdtGate(36, (uint32_t)irq4, 0x08, 0x8E);
    setIdtGate(37, (uint32_t)irq5, 0x08, 0x8E);
    setIdtGate(38, (uint32_t)irq6, 0x08, 0x8E);
    setIdtGate(39, (uint32_t)irq7, 0x08, 0x8E);
    setIdtGate(40, (uint32_t)irq8, 0x08, 0x8E);
    setIdtGate(41, (uint32_t)irq9, 0x08, 0x8E);
    setIdtGate(42, (uint32_t)irq10, 0x08, 0x8E);
    setIdtGate(43, (uint32_t)irq11, 0x08, 0x8E);
    setIdtGate(44, (uint32_t)irq12, 0x08, 0x8E);
    setIdtGate(45, (uint32_t)irq13, 0x08, 0x8E);
    setIdtGate(46, (uint32_t)irq14, 0x08, 0x8E);
    setIdtGate(47, (uint32_t)irq15, 0x08, 0x8E);

    setIdtGate(128, (uint32_t)isr128, 0x08, 0x8E);
    setIdtGate(177, (uint32_t)isr177, 0x08, 0x8E);

    idt_flush((uint32_t)&idtp);
}

void setIdtGate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags)
{
    idt[num].base_low = base & 0xFFFF;
    idt[num].base_high = (base >> 16) & 0xFFFF;
    idt[num].sel = sel;
    idt[num].always0 = 0;

    if (num == 128 || num == 177)
    {
        idt[num].flags = flags | 0x60;
    }
    else
    {
        idt[num].flags = flags;
    }
}

const char *exception_messages[] = {
    "Division By Zero", "Debug", "Non Maskable Interrupt", "Breakpoint",
    "Into Detected Overflow", "Out of Bounds", "Invalid Opcode", "No Coprocessor",
    "Double fault", "Coprocessor Segment Overrun", "Bad TSS", "Segment not present",
    "Stack fault", "General protection fault", "Page fault", "Unknown Interrupt",
    "Coprocessor Fault", "Alignment Fault", "Machine Check", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved"};

uint32_t isr_handler(struct InterruptRegisters *regs)
{
    if (regs->int_no < 32)
    {
        if (regs->int_no == 14)
        {
            uint32_t faulting_address, cr3;
            __asm__ volatile("mov %%cr2, %0" : "=r"(faulting_address));
            __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
            printf("Page Fault at Virtual Address: 0x%x (error code: 0x%x, CR3: 0x%x)\n", 
                   faulting_address, regs->err_code, cr3);
        }

        print(exception_messages[regs->int_no]);
        print("\n");
        print("Exception! System Halted\n");
        for (;;)
            ;
    }
    else if (regs->int_no == 128 || regs->int_no == 177)
    {
        return syscall_handler(regs);
    }
    return (uint32_t)regs;
}

void *irq_routines[16] = {0};

void irq_install_handler(int irq, void (*handler)(struct InterruptRegisters *r))
{
    // printf("DEBUD: irq hander address %p , irq number %d \n",handler,irq);
    irq_routines[irq] = handler;
}

void irq_uninstall_handler(int irq) { irq_routines[irq] = 0; }

uint32_t irq_handler(struct InterruptRegisters *regs)
{

    int irq = regs->int_no - 32;

    // printf("[IRQ]: Fired IRQ %d\n", irq);

    void (*handler)(struct InterruptRegisters *regs) = irq_routines[irq];
    if (handler)
        handler(regs);
    else
        printf("[IRQ]: No handler for IRQ %d\n", irq);

    if (regs->int_no >= 40)
        outPortB(0xA0, 0x20);
    outPortB(0x20, 0x20);

    if (regs->int_no == 32)
        return schedule((uint32_t)regs);
    return (uint32_t)regs;
}
