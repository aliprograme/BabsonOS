#ifndef TIMER_H
#define TIMER_H

#include "stdint.h"
#include "idt.h"

extern uint32_t uptime_seconds;

extern uint32_t clock_seconds;
extern uint32_t clock_minutes;
extern uint32_t clock_hours;

void initTimer();

uint64_t getTicks();

uint32_t getUptimeSeconds();

#endif