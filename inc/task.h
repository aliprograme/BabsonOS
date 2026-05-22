#ifndef TASK_H
#define TASK_H

#include "stdint.h"

typedef struct {
    uint32_t eax, ecx, edx, ebx;
    uint32_t esp, ebp, esi, edi;
    uint32_t eip;
    uint32_t eflags;
} __attribute__((packed)) CpuContext;

typedef struct Task {
    int id;
    uint32_t esp;
    uint32_t kstack;     // Added: Top of kernel stack for this task
    int isUser;          // Added: Flag for Ring 3 vs Ring 0
    uint32_t pageDirectory;
    struct Task* next;
} Task;

// Public Multitasking API
void initScheduler(void);
void* createTask(void (*entry_point)(void));
void createUserTask(void (*entry_point)(void)); // Added: New API for Ring 3
void createUserTaskWithPageDir(
    void (*entry)(void),
    uint32_t* pageDir,
    uint32_t user_stack);
uint32_t schedule(uint32_t current_esp);

// Add this line so C files know currentTask is global
extern Task* volatile currentTask;

// ADD THIS LINE: Tells the compiler this function exists in assembly
extern void switch_context(void); 

#endif