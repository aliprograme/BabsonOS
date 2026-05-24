#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H

#include "stdint.h"

struct InterruptRegisters;

uint32_t syscall_handler(struct InterruptRegisters* regs);

#endif