//timer.c - Implements the system timer using the Programmable Interval Timer (PIT)
#include "stdint.h"
#include "util.h"
#include "idt.h"
#include "timer.h"
#include "task.h"

uint64_t ticks; 
const uint32_t freq = 100; 

void onIrq0(struct InterruptRegisters *regs){
    (void)regs; 
    ticks += 1; 

}

void initTimer(){
    ticks = 0; // Initialize tick count
    irq_install_handler(0, &onIrq0); // Install the timer interrupt handler

    // 1193181 Hz Internal Oscillator base calculation
    uint32_t divisor = 1193180 / freq; 

    // 0011 0110 -> Mode 3 square wave generator, accessing low/high bytes sequentially
    outPortB(0x43, 0x36); 

    // Write divisor components to PIT Data Port Channel 0
    outPortB(0x40, (uint8_t)(divisor & 0xFF)); 
    outPortB(0x40, (uint8_t)((divisor >> 8) & 0xFF)); 
}