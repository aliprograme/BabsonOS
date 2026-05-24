#ifndef IDT_H
#define IDT_H

#include "stdint.h"
struct InterruptRegisters;

void irq_install_handler(int irq, void (*handler)(struct InterruptRegisters *));
uint32_t syscall_handler(struct InterruptRegisters* regs);
void sys_print(const char* message) ;
void sys_clear();
void sys_exit();

#define SYS_PRINT 0
#define SYS_CLEAR 1
#define SYS_READ 2
#define SYS_EXIT 3
#define SYS_LS 4
#define SYS_CAT 5
#define SYS_PS 6
#define SYS_UPTIME 7
#define SYS_REBOOT 8
#define SYS_FREE 9
#define SYS_KILL 10
#define SYS_EXEC 11
#define SYS_HEAP 12
#define SYS_HELP 13
#define SYS_FIND_PID 14
#define SYS_YIELD 15
#define SYS_WAIT 16
#define SYS_OPEN 17
#define SYS_CLOSE 18
#define SYS_WRITE 19
#define SYS_READ_VFS 20

typedef struct {
    uint16_t base_low;
    uint16_t sel;
    uint8_t always0;
    uint8_t flags;
    uint16_t base_high;;
} __attribute__((packed)) idt_entry;

typedef struct {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) idt_ptr;

void initIdt();
void setIdtGate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);

uint32_t isr_handler(struct InterruptRegisters* regs);

extern void isr0();
extern void isr1();
extern void isr2();
extern void isr3();
extern void isr4();
extern void isr5();
extern void isr6();
extern void isr7();
extern void isr8();
extern void isr9();
extern void isr10();
extern void isr11();
extern void isr12();
extern void isr13();
extern void isr14();
extern void isr15();
extern void isr16();
extern void isr17();
extern void isr18();
extern void isr19();
extern void isr20();
extern void isr21();
extern void isr22();
extern void isr23();
extern void isr24();
extern void isr25();
extern void isr26();
extern void isr27();
extern void isr28();
extern void isr29();
extern void isr30();
extern void isr31();

extern void isr128();
extern void isr177();

extern void irq0();
extern void irq1();
extern void irq2();
extern void irq3();
extern void irq4();
extern void irq5();
extern void irq6();
extern void irq7();
extern void irq8();
extern void irq9();
extern void irq10();
extern void irq11();
extern void irq12();
extern void irq13();
extern void irq14();
extern void irq15();


#endif