// task.c - Implements a simple cooperative multitasking scheduler for BabsonOS
#include "task.h"
#include "kmalloc.h"
#include "memory.h"
#include "stdio.h"
#include "util.h"
#include "gdt/gdt.h" // For tss_entry.

Task *volatile currentTask = NULL;
Task *volatile taskListHead = NULL;
static int nextTaskId = 1;

void initScheduler(void)
{
    Task *mainTask = (Task *)kmalloc(sizeof(Task));
    mainTask->id = 0;
    mainTask->tgid = 0;
    mainTask->parent = NULL;
    mainTask->child_wait_queue = NULL;

    uint32_t current_esp;
    __asm__ volatile("mov %%esp, %0" : "=r"(current_esp));
    mainTask->esp = current_esp;
    mainTask->kstack = current_esp; 
    mainTask->isUser = 0;
    mainTask->heap_end = 0;
    mainTask->mmap_base = 0;
    mainTask->state = TASK_STATE_RUNNING; 

    mainTask->pageDirectory = (uint32_t)memGetCurrentPageDir();
    mainTask->next = mainTask; 

    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        mainTask->fd_table[i] = NULL;
    }

    currentTask = mainTask;  
    taskListHead = mainTask; 

    printf("[SCHEDULER]: Multitasking engine initialized.\n");
}

void *createTask(void (*entry_point)(void))
{
    void *kmallocAdd = kmalloc(sizeof(Task));
    Task *newTask = (Task *)kmallocAdd;
    newTask->id = nextTaskId++;

    newTask->pageDirectory = (uint32_t)memGetCurrentPageDir();
    newTask->isUser = 0;
    newTask->heap_end = 0;
    newTask->mmap_base = 0;
    newTask->state = 1; // Explicit state initialization

    uint32_t stack_alloc = (uint32_t)kmalloc(4096);
    uint32_t *stack = (uint32_t *)(stack_alloc + 4096);

    newTask->kstack = (uint32_t)stack;

    // --- Core Architecture Standardized Frame ---
    *(--stack) = 0x0202;                // EFLAGS
    *(--stack) = 0x08;                  // CS
    *(--stack) = (uint32_t)entry_point; // EIP

    *(--stack) = 0;                     // Error Code
    *(--stack) = 32;                    // Interrupt Vector

    *(--stack) = 0;                     // EAX
    *(--stack) = 0;                     // ECX
    *(--stack) = 0;                     // EDX
    *(--stack) = 0;                     // EBX
    *(--stack) = (uint32_t)stack;       // ESP
    *(--stack) = 0;                     // EBP
    *(--stack) = 0;                     // ESI
    *(--stack) = 0;                     // EDI

    // Standardize segments across all tasks to prevent corruption on context switch pops
    *(--stack) = 0x10;                  // GS
    *(--stack) = 0x10;                  // FS
    *(--stack) = 0x10;                  // ES
    *(--stack) = 0x10;                  // DS

    newTask->esp = (uint32_t)stack;

    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        newTask->fd_table[i] = NULL;
    }

    newTask->next = taskListHead->next;
    taskListHead->next = newTask;

    return kmallocAdd;
}

void *createUserTaskWithPageDir(void (*entry)(void), uint32_t *pageDir, uint32_t user_stack)
{
    void *kmallocAdd = kmalloc(sizeof(Task));
    Task *newTask = (Task *)kmallocAdd;

    newTask->id = nextTaskId++;
    newTask->tgid = newTask->id;
    newTask->parent = currentTask;
    newTask->child_wait_queue = NULL;
    newTask->pageDirectory = (uint32_t)pageDir;
    newTask->heap_end = 0x40000000; // Start heap at 1GB
    newTask->mmap_base = 0x80000000; // Start mmap region at 2GB 
    newTask->isUser = 1;
    newTask->state = TASK_STATE_RUNNING; 

    uint32_t kstack = (uint32_t)kmalloc(4096); // Allocate kernel stack for this user task
    newTask->kstack = kstack + 4096; // Point to top of kernel stack 

    uint32_t *stack = (uint32_t *)newTask->kstack; // Start at top of kernel stack and build downward

    *(--stack) = 0x23;            // SS
    *(--stack) = user_stack;      // ESP
    *(--stack) = 0x202;           // EFLAGS
    *(--stack) = 0x1B;            // CS
    *(--stack) = (uint32_t)entry; // EIP

    *(--stack) = 0;               // Error Code
    *(--stack) = 32;              // Interrupt Vector

    *(--stack) = 0;               // EAX
    *(--stack) = 0;               // ECX
    *(--stack) = 0;               // EDX
    *(--stack) = 0;               // EBX
    *(--stack) = 0;               // ESP placeholder
    *(--stack) = 0;               // EBP
    *(--stack) = 0;               // ESI
    *(--stack) = 0;               // EDI

    *(--stack) = 0x23;            // GS
    *(--stack) = 0x23;            // FS
    *(--stack) = 0x23;            // ES
    *(--stack) = 0x23;            // DS

    newTask->esp = (uint32_t)stack; // Set ESP to point to our crafted userland stack frame

    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        newTask->fd_table[i] = NULL;
    }

    newTask->next = taskListHead->next; 
    taskListHead->next = newTask;
    return kmallocAdd;
}

uint32_t schedule(uint32_t current_esp)
{
    if (!currentTask)
        return current_esp;

    if (current_esp != 0)
    {
        currentTask->esp = current_esp;
    }

    Task *start = currentTask;

    do
    {
        currentTask = currentTask->next;
        if (currentTask->state == 1)
            break;
    } while (currentTask != start);

    if (currentTask->state != 1)
        currentTask = start;

    memChangePageDir((uint32_t *)currentTask->pageDirectory);
    tss_entry.esp0 = currentTask->kstack;

    return currentTask->esp;
}

int killTask(int pid)
{
    if (pid == 0 || pid == 1)
    {
        printf("[TASK]: Safety abort - cannot kill system core processes.\n");
        return -1;
    }

    if (taskListHead == NULL)
        return -1;

    Task *prev = taskListHead;
    Task *curr = taskListHead;

    do
    {
        if (curr->id == pid)
        {
            prev->next = curr->next;
            if (curr == taskListHead)
                taskListHead = curr->next;

            curr->state = TASK_STATE_DEAD;
            if (curr->parent)
            {
                wake_up_all(&curr->parent->child_wait_queue);
            }

            if (curr != currentTask)
            {
                for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
                {
                    if (curr->fd_table[i])
                    {
                        vfs_close_for_task(curr, i);
                    }
                }
                kfree((void *)(curr->kstack - 4096));

                // Check if other threads are using this page directory
                int threads_left = 0;
                Task *t = taskListHead;
                do {
                    if (t != curr && t->pageDirectory == curr->pageDirectory) {
                        threads_left = 1;
                        break;
                    }
                    t = t->next;
                } while (t != taskListHead);

                if (!threads_left && curr->pageDirectory && curr->pageDirectory != (uint32_t)memGetCurrentPageDir())
                {
                    memFreePageDir((uint32_t *)curr->pageDirectory);
                }
                kfree(curr);
                printf("[TASK]: Process %d clean teardown successful.\n", pid);
            }
            return 0;
        }
        prev = curr;
        curr = curr->next;
    } while (curr != taskListHead);

    return -1;
}

void listProcesses(void)
{
    printf("PID  |  Mode    |  PageDir    |  KStack\n");
    printf("-----|----------|-------------|-----------\n");

    if (taskListHead == NULL)
        return;

    Task *current = taskListHead;
    do
    {
        printf(" %d   |  %s  |  0x%x  |  0x%x\n",
               current->id,
               current->isUser ? "USER  " : "KERNEL",
               current->pageDirectory ? current->pageDirectory - KERNEL_START : 0,
               current->kstack);
        current = current->next;
    } while (current != taskListHead);
}

int sys_find_pid(int pid)
{
    if (!taskListHead)
        return 0;

    Task *t = taskListHead;
    do
    {
        if (t->id == pid && t->state == 1)
            return 1;
        t = t->next;
    } while (t != taskListHead);

    return 0;
}

int sys_fork(void *r)
{
    struct InterruptRegisters *regs = (struct InterruptRegisters *)r;

    uint32_t *new_pd = memClonePageDir((uint32_t *)currentTask->pageDirectory);
    if (!new_pd)
        return -1;

    Task *child = (Task *)kmalloc(sizeof(Task));
    child->id = nextTaskId++;
    child->tgid = child->id;
    child->parent = currentTask;
    child->pageDirectory = (uint32_t)new_pd;
    child->heap_end = currentTask->heap_end;
    child->mmap_base = currentTask->mmap_base;
    child->isUser = currentTask->isUser;
    child->state = TASK_STATE_RUNNING;

    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        child->fd_table[i] = currentTask->fd_table[i];
        if (child->fd_table[i])
        {
            child->fd_table[i]->ref_count++;
        }
    }

    uint32_t kstack = (uint32_t)kmalloc(4096);
    child->kstack = kstack + 4096;

    uint32_t used_stack = currentTask->kstack - (uint32_t)regs;
    uint32_t child_regs_ptr = child->kstack - used_stack;

    memcpy((void *)child_regs_ptr, (void *)regs, used_stack);
    child->esp = child_regs_ptr;

    struct InterruptRegisters *child_regs = (struct InterruptRegisters *)child_regs_ptr;
    child_regs->eax = 0;

    child->next = taskListHead->next;
    taskListHead->next = child;

    return child->id;
    }

    int sys_thread_create(void (*entry)(void), void *arg, void *user_stack)
    {
    Task *newTask = (Task *)kmalloc(sizeof(Task));

    newTask->id = nextTaskId++;
    newTask->tgid = currentTask->tgid; // Share thread group ID
    newTask->parent = currentTask;
    newTask->child_wait_queue = NULL;
    newTask->pageDirectory = currentTask->pageDirectory; // Share address space
    newTask->heap_end = currentTask->heap_end;
    newTask->mmap_base = currentTask->mmap_base;
    newTask->isUser = 1;
    newTask->state = TASK_STATE_RUNNING; 

    uint32_t kstack = (uint32_t)kmalloc(4096); 
    newTask->kstack = kstack + 4096; 

    uint32_t *stack = (uint32_t *)newTask->kstack;

    // Set up userland stack frame
    *(--stack) = 0x23;            // SS
    *(--stack) = (uint32_t)user_stack; // ESP
    *(--stack) = 0x202;           // EFLAGS
    *(--stack) = 0x1B;            // CS
    *(--stack) = (uint32_t)entry; // EIP

    *(--stack) = 0;               // Error Code
    *(--stack) = 32;              // Interrupt Vector

    *(--stack) = 0;               // EAX
    *(--stack) = 0;               // ECX
    *(--stack) = 0;               // EDX
    *(--stack) = (uint32_t)arg;   // EBX (Standard ABI: first arg in ebx)
    *(--stack) = 0;               // ESP placeholder
    *(--stack) = 0;               // EBP
    *(--stack) = 0;               // ESI
    *(--stack) = 0;               // EDI

    *(--stack) = 0x23;            // GS
    *(--stack) = 0x23;            // FS
    *(--stack) = 0x23;            // ES
    *(--stack) = 0x23;            // DS

    newTask->esp = (uint32_t)stack;

    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        newTask->fd_table[i] = currentTask->fd_table[i];
        if (newTask->fd_table[i])
        {
            newTask->fd_table[i]->ref_count++;
        }
    }

    newTask->next = taskListHead->next; 
    taskListHead->next = newTask;

    return newTask->id;
}

void task_sleep(WaitQueue** q)
{
    if (!currentTask) return;

    WaitQueue* node = (WaitQueue*)kmalloc(sizeof(WaitQueue));
    node->task = currentTask;
    node->next = *q;
    *q = node;

    currentTask->state = TASK_STATE_WAITING;
}

void sleep_on(WaitQueue** q)
{
    task_sleep(q);
    __asm__ volatile("int $0x20"); 
}

void wake_up(WaitQueue** q)
{
    if (!*q) return;

    WaitQueue* node = *q;
    *q = node->next;

    node->task->state = TASK_STATE_RUNNING;
    kfree(node);
}

void wake_up_all(WaitQueue** q)
{
    while (*q)
    {
        wake_up(q);
    }
}