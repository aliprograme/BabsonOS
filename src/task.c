//task.c - Implements a simple cooperative multitasking scheduler for BabsonOS
#include "task.h"
#include "kmalloc.h"
#include "stdio.h"
#include "util.h"

Task* volatile currentTask = NULL; 
static Task* volatile taskListHead = NULL;
static int nextTaskId = 1;

void initScheduler(void) {
    Task* mainTask = (Task*)kmalloc(sizeof(Task));
    mainTask->id = 0;
    
    // Grab the actual current ESP right now so it's never 0
    uint32_t current_esp;
    __asm__ volatile("mov %%esp, %0" : "=r"(current_esp));
    mainTask->esp = current_esp; 
    
    mainTask->pageDirectory = 0;
    mainTask->next = mainTask; 
    
    currentTask = mainTask;
    taskListHead = mainTask;
    
    printf("[SCHEDULER]: Multitasking engine initialized.\n");
}

void createTask(void (*entry_point)(void)) {
    Task* newTask = (Task*)kmalloc(sizeof(Task));
    newTask->id = nextTaskId++;
    newTask->pageDirectory = 0;
    
    // Allocate a 4 KiB stack for the task
    uint32_t stack_alloc = (uint32_t)kmalloc(4096);
    uint32_t* stack = (uint32_t*)(stack_alloc + 4096);
    
    // --- PART A: The Hardware IRET Frame ---
    // Since we're staying in kernel space (Ring 0), the processor 
    // only pushes EFLAGS, CS, and EIP when an interrupt triggers.
    *(--stack) = 0x0202;                // EFLAGS (Interrupts enabled bit 9 set!)
    *(--stack) = 0x08;                  // CS (Kernel Code Segment descriptor)
    *(--stack) = (uint32_t)entry_point; // EIP (Where the task begins executing)
    
    // --- PART B: The Interrupt Stub Stub Error / Vector Padding ---
    *(--stack) = 32;                    // int_no (Simulated IRQ 0 vector)
    *(--stack) = 0;                     // err_code
    
    // --- PART C: The pusha Sequence ---
    *(--stack) = 0;                     // EAX
    *(--stack) = 0;                     // ECX
    *(--stack) = 0;                     // EDX
    *(--stack) = 0;                     // EBX
    *(--stack) = (uint32_t)stack;       // ESP (Value doesn't matter; popa ignores it)
    *(--stack) = 0;                     // EBP
    *(--stack) = 0;                     // ESI
    *(--stack) = 0;                     // EDI
    
    // --- PART D: The Segment Selector Preservation ---
    *(--stack) = 0x10;                  // DS (Kernel Data Segment selector)
    
    // Save this fully forged stack top to the TCB
    newTask->esp = (uint32_t)stack;
    
    // Append context node to our circular queue
    newTask->next = taskListHead->next;
    taskListHead->next = newTask;
    
    printf("[SCHEDULER]: Registered Task %d running at address 0x%x\n", newTask->id, (uint32_t)entry_point);
}
// Return the new stack pointer to the assembly stub
uint32_t schedule(uint32_t current_esp) {
    if (currentTask == NULL) {
        return current_esp;
    }

    // 1. Save the stack pointer of the task that was just running
    currentTask->esp = current_esp;

    // 2. Cycle to the next ready task in our circular queue
    currentTask = currentTask->next;

    // 3. Hand back the stack pointer of the incoming task
    return currentTask->esp;
}