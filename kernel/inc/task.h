#ifndef TASK_H
#define TASK_H

#include "stdint.h"
#include "vfs.h"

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
    uint32_t state;      // Added: Task state (e.g., RUNNING, DEAD)
    uint32_t pageDirectory;
    uint32_t heap_end;   // Added: End of userland heap
    uint32_t mmap_base;  // Added: Base for mmap allocations
    File *fd_table[MAX_FILES_PER_PROCESS];
    struct Task* next;
} Task;

// Public Multitasking API
void initScheduler(void);
void* createTask(void (*entry_point)(void));
void* createUserTaskWithPageDir(
    void (*entry)(void),
    uint32_t* pageDir,
    uint32_t user_stack);
void listProcesses(void);
int killTask(int pid);
uint32_t schedule(uint32_t current_esp);
int sys_find_pid(int pid);
int sys_fork(void *regs);

// Add this line so C files know currentTask is global
extern Task *volatile currentTask;
extern Task *volatile taskListHead;

// ADD THIS LINE: Tells the compiler this function exists in assembly
extern void switch_context(void); 

#endif