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

typedef struct Task Task;

typedef struct WaitQueue {
    Task* task;
    struct WaitQueue* next;
} WaitQueue;

struct Task {
    int id;              // Thread ID (TID)
    int tgid;            // Thread Group ID (PID).
    uint32_t esp;        // Saved stack pointer for context switching
    uint32_t kstack;     // Top of kernel stack for this task
    int isUser;          // Flag for Ring 3 vs Ring 0
    uint32_t state;      // Task state (e.g., RUNNING, DEAD, WAITING)
    uint32_t pageDirectory;
    uint32_t heap_end;   // End of userland heap
    uint32_t mmap_base;  // Base for mmap allocations
    File *fd_table[MAX_FILES_PER_PROCESS];
    struct Task* next;
    struct Task* parent; // Parent task for wait()
    WaitQueue* child_wait_queue; // For parent to sleep on child exit
};

#define TASK_STATE_RUNNING 1
#define TASK_STATE_WAITING 2
#define TASK_STATE_DEAD    0

// Public Multitasking API
void initScheduler(void);
void* createTask(void (*entry_point)(void));
void* createUserTaskWithPageDir(
    void (*entry)(void),
    uint32_t* pageDir,
    uint32_t user_stack);
int sys_thread_create(void (*entry)(void), void *arg, void *user_stack);
void listProcesses(void);
int killTask(int pid);
uint32_t schedule(uint32_t current_esp);
int sys_find_pid(int pid);
int sys_fork(void *regs);

void sleep_on(WaitQueue** q);
void task_sleep(WaitQueue** q);
void wake_up(WaitQueue** q);
void wake_up_all(WaitQueue** q);

// Add this line so C files know currentTask is global
extern Task *volatile currentTask;
extern Task *volatile taskListHead;

// ADD THIS LINE: Tells the compiler this function exists in assembly
extern void switch_context(void); 

#endif
