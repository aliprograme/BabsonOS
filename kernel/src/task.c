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

    // Grab the actual current ESP right now so it's never 0
    uint32_t current_esp;
    __asm__ volatile("mov %%esp, %0" : "=r"(current_esp));
    mainTask->esp = current_esp;
    mainTask->kstack = current_esp; // Main kernel task doesn't strictly need this but good for consistency
    mainTask->isUser = 0;
    mainTask->heap_end = 0;
    mainTask->mmap_base = 0;
    mainTask->state = 1; // Mark as RUNNING immediately for simplicity (scheduler can check this)

    // The main task starts in the kernel page directory
    mainTask->pageDirectory = (uint32_t)memGetCurrentPageDir();

    mainTask->next = mainTask; // Circular list with only one task to start cause the idle task is the main task

    // Initialize FD table
    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        mainTask->fd_table[i] = NULL;
    }

    currentTask = mainTask;  // Start the scheduler with the main task as the first task
    taskListHead = mainTask; // Initialize the task list with the main task as the head

    printf("[SCHEDULER]: Multitasking engine initialized.\n");
}

void *createTask(void (*entry_point)(void))
{
    void *kmallocAdd = kmalloc(sizeof(Task));
    Task *newTask = (Task *)kmallocAdd;
    newTask->id = nextTaskId++;

    // Kernel tasks share the current (likely kernel) page directory
    newTask->pageDirectory = (uint32_t)memGetCurrentPageDir();
    newTask->isUser = 0;
    newTask->heap_end = 0;
    newTask->mmap_base = 0;

    // Allocate a 4 KiB stack for the task
    uint32_t stack_alloc = (uint32_t)kmalloc(4096);
    uint32_t *stack = (uint32_t *)(stack_alloc + 4096);

    newTask->kstack = (uint32_t)stack;

    // --- PART A: The Hardware IRET Frame ---
    *(--stack) = 0x0202;                // EFLAGS
    *(--stack) = 0x08;                  // CS
    *(--stack) = (uint32_t)entry_point; // EIP

    // --- PART B: The Interrupt Stub Stub Error / Vector Padding ---
    *(--stack) = 32;
    *(--stack) = 0;

    // --- PART C: The pusha Sequence ---
    *(--stack) = 0; // EAX
    *(--stack) = 0; // ECX
    *(--stack) = 0; // EDX
    *(--stack) = 0; // EBX
    --stack;
    *stack = (uint32_t)stack; // ESP (Value doesn't matter; popa ignores it)
    *(--stack) = 0;           // EBP
    *(--stack) = 0;           // ESI
    *(--stack) = 0;           // EDI

    // --- PART D: The Segment Selector Preservation ---
    *(--stack) = 0x10; // DS

    newTask->esp = (uint32_t)stack;

    // Initialize FD table
    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        newTask->fd_table[i] = NULL;
    }

    newTask->next = taskListHead->next;
    taskListHead->next = newTask;

    // printf("[SCHEDULER]: Registered Kernel Task %d running at address 0x%x\n", newTask->id, (uint32_t)entry_point);
    return kmallocAdd;
}

void *createUserTaskWithPageDir(
    void (*entry)(void),
    uint32_t *pageDir,
    uint32_t user_stack)
{
    void *kmallocAdd = kmalloc(sizeof(Task));
    Task *newTask = (Task *)kmallocAdd;

    newTask->id = nextTaskId++;
    newTask->pageDirectory = (uint32_t)pageDir;
    newTask->heap_end = 0x40000000; // Standard starting address for user heap
    newTask->mmap_base = 0x80000000; // Start mmaps at 2GB
    newTask->isUser = 1;
    newTask->state = 1; // Mark as RUNNING immediately for simplicity (scheduler can check this)

    // kernel stack (for interrupts)
    uint32_t kstack = (uint32_t)kmalloc(4096);
    newTask->kstack = kstack + 4096;

    uint32_t *stack = (uint32_t *)newTask->kstack;

    *(--stack) = 0x23;            // SS
    *(--stack) = user_stack;      // ESP
    *(--stack) = 0x202;           // EFLAGS
    *(--stack) = 0x1B;            // CS
    *(--stack) = (uint32_t)entry; // EIP

    // Padding for interrupt stub (Order must match InterruptRegisters struct)
    *(--stack) = 0;  // Error Code (higher address)
    *(--stack) = 32; // Interrupt Number (lower address)

    // pusha (Order: EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI)
    *(--stack) = 0; // eax
    *(--stack) = 0; // ecx
    *(--stack) = 0; // edx
    *(--stack) = 0; // ebx
    *(--stack) = 0; // esp (placeholder)
    *(--stack) = 0; // ebp
    *(--stack) = 0; // esi
    *(--stack) = 0; // edi

    *(--stack) = 0x23; // GS
    *(--stack) = 0x23; // FS
    *(--stack) = 0x23; // ES
    *(--stack) = 0x23; // DS

    newTask->esp = (uint32_t)stack;

    // Initialize FD table
    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        newTask->fd_table[i] = NULL;
    }

    // add to scheduler
    newTask->next = taskListHead->next; 
    // 0 -> 1
    // 0 -> 2 -> 1
    // 0 -> 3 -> 2 -> 1
    taskListHead->next = newTask;
    // printf("[SCHEDULER]: Registered User Task %d running at address 0x%x\n", newTask->id, (uint32_t)entry);
    return kmallocAdd;
}

uint32_t schedule(uint32_t current_esp)
{
    if (!currentTask)
        return current_esp;

    // Only save the context if it's a valid one (non-zero)
    if (current_esp != 0)
    {
        currentTask->esp = current_esp;
    }

    Task *start = currentTask;

    // 🔥 STRICT: skip ALL dead tasks safely
    do
    {
        currentTask = currentTask->next;

        if (currentTask->state == 1)
            break;

    } while (currentTask != start);

    // If everything is dead → stay in current task
    if (currentTask->state != 1)
        currentTask = start;

    // Always reload the page directory on a task switch.
    // This is safer than the last_pd optimization, as it ensures the TLB
    // is flushed and the MMU is perfectly in sync with the new task's state.
    memChangePageDir((uint32_t *)currentTask->pageDirectory);

    tss_entry.esp0 = currentTask->kstack;

    return currentTask->esp;
}

int killTask(int pid)
{
    if (pid == 0)
    {
        printf("[TASK]: Cannot kill idle task\n");
        return -1;
    }

    if (pid == 1)
    {
        printf("[TASK]: Cannot kill init!\n");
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
            // 1. REMOVE FROM SCHEDULER FIRST (IMPORTANT)
            prev->next = curr->next;

            if (curr == taskListHead)
                taskListHead = curr->next;

            // 2. MARK DEAD
            curr->state = 0;

            // 3. IF IT IS NOT THE CURRENT TASK, WE CAN CLEAN UP NOW
            if (curr != currentTask)
            {

                // CLOSE ALL OPEN FILES
                for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
                {
                    if (curr->fd_table[i])
                    {
                        vfs_close_for_task(curr, i);
                    }
                }

                // FREE KERNEL STACK
                kfree((void *)(curr->kstack - 4096));

                // FREE PAGE DIRECTORY
                if (curr->pageDirectory &&
                    curr->pageDirectory != (uint32_t)memGetCurrentPageDir())
                {
                    memFreePageDir((uint32_t *)curr->pageDirectory);
                }

                // FREE TASK STRUCT
                kfree(curr);
                printf("[TASK]: Process %d killed and cleaned up\n", pid);
            }
            else
            {
                // If it IS the current task, we just mark it dead and removed from the list.
                // The actual task struct and stack will remain as "zombie" memory for now
                // to avoid crashing while the CPU is still using this stack.
                // printf("[TASK]: Process %d marked as DEAD (zombie)\n", pid);
            }

            return 0;
        }

        prev = curr;
        curr = curr->next;

    } while (curr != taskListHead);

    printf("[TASK]: PID %d not found\n", pid);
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

    // 1. Clone the address space
    uint32_t *new_pd = memClonePageDir((uint32_t *)currentTask->pageDirectory);
    if (!new_pd)
        return -1;

    // 2. Allocate new task structure
    Task *child = (Task *)kmalloc(sizeof(Task));
    child->id = nextTaskId++;
    child->pageDirectory = (uint32_t)new_pd;
    child->heap_end = currentTask->heap_end;
    child->mmap_base = currentTask->mmap_base;
    child->isUser = currentTask->isUser;
    child->state = 1;

    // 3. Clone File Descriptor table (increment ref_counts)
    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        child->fd_table[i] = currentTask->fd_table[i];
        if (child->fd_table[i])
        {
            child->fd_table[i]->ref_count++;
        }
    }

    // 4. Setup Kernel Stack
    // We need to copy the kernel stack content so the child can "return" from the same place
    uint32_t kstack = (uint32_t)kmalloc(4096);
    child->kstack = kstack + 4096;

    // Calculate how much of the stack is actually used
    // currentTask->kstack is the top. regs is the current position.
    uint32_t used_stack = currentTask->kstack - (uint32_t)regs;
    uint32_t child_regs_ptr = child->kstack - used_stack;

    memcpy((void *)child_regs_ptr, (void *)regs, used_stack);

    child->esp = child_regs_ptr;

    // 5. Set return values
    // Child's EAX should be 0
    struct InterruptRegisters *child_regs = (struct InterruptRegisters *)child_regs_ptr;
    child_regs->eax = 0;

    // 6. Add to scheduler
    child->next = taskListHead->next;
    taskListHead->next = child;

    // printf("[SCHEDULER]: Forked task %d (parent %d)\n", child->id, currentTask->id);

    // Parent returns child's PID
    return child->id;
}
