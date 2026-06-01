//timer.c - Implements the system timer using the Programmable Interval Timer (PIT)
#include "stdint.h"
#include "util.h"
#include "idt.h"
#include "timer.h"
#include "task.h"
#include "tcp.h"

const uint32_t freq = 100; 

uint64_t ticks = 0;
uint32_t uptime_seconds = 0;

// Use a simple 32-bit sub-tick counter to track seconds cleanly without 64-bit math
static uint32_t ms_ticks = 0;

uint32_t clock_seconds;
uint32_t clock_minutes;
uint32_t clock_hours;

void onIrq0(struct InterruptRegisters *regs)
{
    ticks++;
    ms_ticks++;

    tcp_tick();

    // Safe 32-bit modulo operation
    if (ms_ticks >= freq)
    {
        ms_ticks = 0; // Reset sub-counter
        
        uptime_seconds++;
        clock_seconds++;

        if (clock_seconds >= 60)
        {
            clock_seconds = 0;
            clock_minutes++;

            if (clock_minutes >= 60)
            {
                clock_minutes = 0;
                clock_hours++;

                if (clock_hours >= 24)
                {
                    clock_hours = 0;
                }
            }
        }
    }

}

void initTimer()
{
    ticks = 0;                        // Initialize tick count
    ms_ticks = 0;                     // Initialize sub-tick tracking
    uptime_seconds = 0;
    irq_install_handler(0, &onIrq0); // Install the timer interrupt handler

    // 1193181 Hz Internal Oscillator base calculation
    uint32_t divisor = 1193180 / freq; 

    // 0011 0110 -> Mode 3 square wave generator, accessing low/high bytes sequentially
    outPortB(0x43, 0x36); 

    // Write divisor components to PIT Data Port Channel 0
    outPortB(0x40, (uint8_t)(divisor & 0xFF)); 
    outPortB(0x40, (uint8_t)((divisor >> 8) & 0xFF)); 
}

uint64_t getTicks() 
{
    return ticks;
    
}

uint32_t getUptimeSeconds()
{
    return uptime_seconds;
}