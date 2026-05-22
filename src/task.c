//task.c - Implements a simple cooperative multitasking scheduler for BabsonOS
#include "task.h"
#include "kmalloc.h"
#include "memory.h"
#include "stdio.h"
#include "util.h"
#include "gdt/gdt.h" // For tss_entry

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
    mainTask->kstack = current_esp; // Main kernel task doesn't strictly need this but good for consistency
    mainTask->isUser = 0;
    
    mainTask->pageDirectory = 0;
    mainTask->next = mainTask; 
    
    currentTask = mainTask;
    taskListHead = mainTask;
    
    printf("[SCHEDULER]: Multitasking engine initialized.\n");
}

void* createTask(void (*entry_point)(void)) {
    void* kmallocAdd = kmalloc(sizeof(Task));
    Task* newTask = (Task*)kmallocAdd;
    newTask->id = nextTaskId++;
    newTask->pageDirectory = 0;
    newTask->isUser = 0;
    
    // Allocate a 4 KiB stack for the task
    uint32_t stack_alloc = (uint32_t)kmalloc(4096);
    uint32_t* stack = (uint32_t*)(stack_alloc + 4096);
    
    newTask->kstack = (uint32_t)stack;

    // --- PART A: The Hardware IRET Frame ---
    *(--stack) = 0x0202;                // EFLAGS
    *(--stack) = 0x08;                  // CS
    *(--stack) = (uint32_t)entry_point; // EIP
    
    // --- PART B: The Interrupt Stub Stub Error / Vector Padding ---
    *(--stack) = 32;                    
    *(--stack) = 0;                     
    
    // --- PART C: The pusha Sequence ---
    *(--stack) = 0;                     // EAX
    *(--stack) = 0;                     // ECX
    *(--stack) = 0;                     // EDX
    *(--stack) = 0;                     // EBX
    --stack;
    *stack = (uint32_t)stack;           // ESP (Value doesn't matter; popa ignores it)
    *(--stack) = 0;                     // EBP
    *(--stack) = 0;                     // ESI
    *(--stack) = 0;                     // EDI
    
    // --- PART D: The Segment Selector Preservation ---
    *(--stack) = 0x10;                  // DS
    
    newTask->esp = (uint32_t)stack;
    
    newTask->next = taskListHead->next;
    taskListHead->next = newTask;
    
    printf("[SCHEDULER]: Registered Kernel Task %d running at address 0x%x\n", newTask->id, (uint32_t)entry_point);
    printf("[SCHEDULER]: Task %d Heap Block Address = %p \n", newTask->id,kmallocAdd);
    return kmallocAdd;
}

void createUserTaskWithPageDir(
    void (*entry)(void),
    uint32_t* pageDir,
    uint32_t user_stack)
{
    Task* newTask = (Task*)kmalloc(sizeof(Task));

    newTask->id = nextTaskId++;
    newTask->pageDirectory = (uint32_t)pageDir;
    newTask->isUser = 1;

    // kernel stack (unchanged)
    uint32_t kstack = (uint32_t)kmalloc(4096);
    newTask->kstack = kstack + 4096;

    uint32_t* stack = (uint32_t*)newTask->kstack;

    *(--stack) = 0x23;                // SS
    *(--stack) = user_stack;          // ESP
    *(--stack) = 0x202;               // EFLAGS
    *(--stack) = 0x1B;               // CS
    *(--stack) = (uint32_t)entry;    // EIP

    newTask->esp = (uint32_t)stack;

    // add to scheduler
    newTask->next = taskListHead->next;
    taskListHead->next = newTask;
}

// Return the new stack pointer to the assembly stub
uint32_t schedule(uint32_t current_esp) {
    if (currentTask == NULL) {
        return current_esp;
    }

    currentTask->esp = current_esp;
    currentTask = currentTask->next;

    memChangePageDir((uint32_t*)currentTask->pageDirectory);

    // Update the TSS esp0 so that if this task is Ring 3, 
    // any subsequent interrupts land on its private kernel stack.
    tss_entry.esp0 = currentTask->kstack;

    return currentTask->esp;
}

void createUserTask(void (*entry_point)(void)) {
    Task* newTask = (Task*)kmalloc(sizeof(Task));
    newTask->id = nextTaskId++;
    newTask->pageDirectory = 0;
    newTask->isUser = 1;

    // 1. Allocate Kernel Stack (for interrupts)
    // This stays in Ring 0 and doesn't need USER bit.
    uint32_t kstack_alloc = (uint32_t)kmalloc(4096);
    uint32_t* kstack = (uint32_t*)(kstack_alloc + 4096);
    newTask->kstack = (uint32_t)kstack;

    // 2. Allocate User Stack in User Space (below 0xC0000000)
    uint32_t ustack_phys = pmmAllocPageFrame();
    uint32_t ustack_virt = 0x7FFFF000; // Just an example user stack location
    memMapPage(ustack_virt, ustack_phys, PAGE_FLAG_WRITE | PAGE_FLAG_USER);
    uint32_t* ustack = (uint32_t*)(ustack_virt + 4096);

    // --- PART A: The Hardware IRET Frame for Ring 3 ---
    // When returning to Ring 3, the CPU pops: EIP, CS, EFLAGS, ESP, SS
    *(--kstack) = 0x23;                 // SS (User Data Segment: 0x20 | 3)
    *(--kstack) = (uint32_t)ustack;     // ESP (User Stack Pointer)
    *(--kstack) = 0x202;                // EFLAGS (Interrupts enabled)
    *(--kstack) = 0x1B;                 // CS (User Code Segment: 0x18 | 3)
    *(--kstack) = (uint32_t)entry_point; // EIP

    // --- PART B: Interrupt Stub Padding ---
    *(--kstack) = 32;
    *(--kstack) = 0;

    // --- PART C: pusha Sequence ---
    *(--kstack) = 0; // EAX
    *(--kstack) = 0; // ECX
    *(--kstack) = 0; // EDX
    *(--kstack) = 0; // EBX
    --kstack;
    *kstack = (uint32_t)ustack; // ESP (ignored by popa)
    *(--kstack) = 0; // EBP
    *(--kstack) = 0; // ESI
    *(--kstack) = 0; // EDI

    // --- PART D: Segment Selectors ---
    *(--kstack) = 0x23; // DS (User Data Segment)

    newTask->esp = (uint32_t)kstack;

    // Append context node to our circular queue
    newTask->next = taskListHead->next;
    taskListHead->next = newTask;

    printf("[SCHEDULER]: Registered User Task %d running at address 0x%x (Stack: 0x%x)\n\n", 
           newTask->id, (uint32_t)entry_point, (uint32_t)ustack);
}
