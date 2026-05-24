#include "idt.h"
#include "util.h"
#include "vga.h"
#include "vfs.h"
#include "task.h"
#include "timer.h"
#include "memory.h"
#include "exec.h"
#include "kmalloc.h"
#include "stdio.h"

extern volatile bool line_ready;
extern uint16_t line;
extern int start_line;
extern void redraw_line();
extern void clear_input_buffer();
extern void process_command(char *cmd);
extern char *get_input_buffer();
extern char *tarfs_cat(const char *filename, uint32_t *out_size);
extern void tarfs_list_files(void);

idt_entry idt[256]; // IDT (256 entries)  → contains interrupt handlers
idt_ptr idtp;       // tells CPU where the IDT is in memory

extern void idt_flush();

void initIdt()
{
    idtp.limit = sizeof(idt_entry) * 256 - 1; 
    idtp.base = (uint32_t)&idt;

    memset(&idt, 0, sizeof(idt_entry) * 256);

    outPortB(0x20, 0x11);
    outPortB(0xA0, 0x11);
    outPortB(0x21, 0x20);
    outPortB(0xA1, 0x28);
    outPortB(0x21, 0x04);
    outPortB(0xA1, 0x02);
    outPortB(0x21, 0x01);
    outPortB(0xA1, 0x01);
    outPortB(0x21, 0x0);
    outPortB(0xA1, 0x0);

    for (int i = 0; i < 32; i++) setIdtGate(i, 0, 0x08, 0x8E); // Placeholders
    
    setIdtGate(0, (uint32_t)isr0, 0x08, 0x8E);
    setIdtGate(1, (uint32_t)isr1, 0x08, 0x8E);
    setIdtGate(2, (uint32_t)isr2, 0x08, 0x8E);
    setIdtGate(3, (uint32_t)isr3, 0x08, 0x8E);
    setIdtGate(4, (uint32_t)isr4, 0x08, 0x8E);
    setIdtGate(5, (uint32_t)isr5, 0x08, 0x8E);
    setIdtGate(6, (uint32_t)isr6, 0x08, 0x8E);
    setIdtGate(7, (uint32_t)isr7, 0x08, 0x8E);
    setIdtGate(8, (uint32_t)isr8, 0x08, 0x8E);
    setIdtGate(9, (uint32_t)isr9, 0x08, 0x8E);
    setIdtGate(10, (uint32_t)isr10, 0x08, 0x8E);
    setIdtGate(11, (uint32_t)isr11, 0x08, 0x8E);
    setIdtGate(12, (uint32_t)isr12, 0x08, 0x8E);
    setIdtGate(13, (uint32_t)isr13, 0x08, 0x8E);
    setIdtGate(14, (uint32_t)isr14, 0x08, 0x8E);
    setIdtGate(15, (uint32_t)isr15, 0x08, 0x8E);
    setIdtGate(16, (uint32_t)isr16, 0x08, 0x8E);
    setIdtGate(17, (uint32_t)isr17, 0x08, 0x8E);
    setIdtGate(18, (uint32_t)isr18, 0x08, 0x8E);
    setIdtGate(19, (uint32_t)isr19, 0x08, 0x8E);
    setIdtGate(20, (uint32_t)isr20, 0x08, 0x8E);
    setIdtGate(21, (uint32_t)isr21, 0x08, 0x8E);
    setIdtGate(22, (uint32_t)isr22, 0x08, 0x8E);
    setIdtGate(23, (uint32_t)isr23, 0x08, 0x8E);
    setIdtGate(24, (uint32_t)isr24, 0x08, 0x8E);
    setIdtGate(25, (uint32_t)isr25, 0x08, 0x8E);
    setIdtGate(26, (uint32_t)isr26, 0x08, 0x8E);
    setIdtGate(27, (uint32_t)isr27, 0x08, 0x8E);
    setIdtGate(28, (uint32_t)isr28, 0x08, 0x8E);
    setIdtGate(29, (uint32_t)isr29, 0x08, 0x8E);
    setIdtGate(30, (uint32_t)isr30, 0x08, 0x8E);
    setIdtGate(31, (uint32_t)isr31, 0x08, 0x8E);

    setIdtGate(32, (uint32_t)irq0, 0x08, 0x8E);
    setIdtGate(33, (uint32_t)irq1, 0x08, 0x8E);
    setIdtGate(34, (uint32_t)irq2, 0x08, 0x8E);
    setIdtGate(35, (uint32_t)irq3, 0x08, 0x8E);
    setIdtGate(36, (uint32_t)irq4, 0x08, 0x8E);
    setIdtGate(37, (uint32_t)irq5, 0x08, 0x8E);
    setIdtGate(38, (uint32_t)irq6, 0x08, 0x8E);
    setIdtGate(39, (uint32_t)irq7, 0x08, 0x8E);
    setIdtGate(40, (uint32_t)irq8, 0x08, 0x8E);
    setIdtGate(41, (uint32_t)irq9, 0x08, 0x8E);
    setIdtGate(42, (uint32_t)irq10, 0x08, 0x8E);
    setIdtGate(43, (uint32_t)irq11, 0x08, 0x8E);
    setIdtGate(44, (uint32_t)irq12, 0x08, 0x8E);
    setIdtGate(45, (uint32_t)irq13, 0x08, 0x8E);
    setIdtGate(46, (uint32_t)irq14, 0x08, 0x8E);
    setIdtGate(47, (uint32_t)irq15, 0x08, 0x8E);

    setIdtGate(128, (uint32_t)isr128, 0x08, 0x8E); 
    setIdtGate(177, (uint32_t)isr177, 0x08, 0x8E); 

    idt_flush((uint32_t)&idtp);
}

void setIdtGate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags)
{
    idt[num].base_low = base & 0xFFFF;
    idt[num].base_high = (base >> 16) & 0xFFFF;
    idt[num].sel = sel;
    idt[num].always0 = 0;
    
    if (num == 128 || num == 177) {
        idt[num].flags = flags | 0x60;
    } else {
        idt[num].flags = flags;
    }
}

const char *exception_messages[] = {
    "Division By Zero", "Debug", "Non Maskable Interrupt", "Breakpoint",
    "Into Detected Overflow", "Out of Bounds", "Invalid Opcode", "No Coprocessor",
    "Double fault", "Coprocessor Segment Overrun", "Bad TSS", "Segment not present",
    "Stack fault", "General protection fault", "Page fault", "Unknown Interrupt",
    "Coprocessor Fault", "Alignment Fault", "Machine Check", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved"};

uint32_t isr_handler(struct InterruptRegisters *regs)
{
    if (regs->int_no < 32)
    {
        if (regs->int_no == 14)
        {
            uint32_t faulting_address;
            __asm__ volatile("mov %%cr2, %0" : "=r"(faulting_address));
            printf("Page Fault at Virtual Address: 0x%x\n", faulting_address);
        }

        print(exception_messages[regs->int_no]);
        print("\n");
        print("Exception! System Halted\n");
        for (;;) ;
    }
    else if (regs->int_no == 128 || regs->int_no == 177)
    {
        return syscall_handler(regs);
    }
    return (uint32_t)regs;
}

uint32_t syscall_handler(struct InterruptRegisters *regs)
{
    uint32_t syscall_id = regs->eax;

    switch (syscall_id)
    {
    case SYS_PRINT:
    {
        const char *str = (const char *)regs->ebx;
        printf("%s", str);
        clear_input_buffer();
        start_line = line;
        break;
    }
    case SYS_CLEAR:
        Reset();
        clear_input_buffer();
        start_line = line;
        break;

    case SYS_READ:
    {
        char *buffer_dest = (char *)regs->ebx;
        uint32_t max_len = regs->ecx;
        while (!line_ready) { __asm__ volatile("sti; hlt; cli"); }
        char *kernel_buffer = get_input_buffer();
        uint32_t i = 0;
        while (kernel_buffer[i] != '\0' && i < max_len - 1) {
            buffer_dest[i] = kernel_buffer[i];
            i++;
        }
        buffer_dest[i] = '\0';
        clear_input_buffer();
        line_ready = false;
        start_line = line;
        redraw_line();
        break;
    }

    case SYS_EXIT:
        printf("[KERNEL]: Task gracefully requested termination via Syscall.\n");
        killTask(currentTask->id);
        return schedule(0);

    case SYS_LS:
    {
        const char *path = (const char *)regs->ebx;
        fs_node_t *dir = fs_root;
        
        if (path && path[0] != '\0') {
            dir = vfs_lookup(path);
        }

        if (!dir || !(dir->flags & VFS_DIRECTORY)) {
            printf("[VFS]: Directory not found: %s\n", path ? path : "/");
        } else {
            printf("Contents of %s:\n", path ? path : "/");
            for (int i = 0; ; i++) {
                struct dirent *de = readdir_fs(dir, i);
                if (!de) break;
                
                fs_node_t *node = finddir_fs(dir, de->name);
                if (node) {
                    printf(" [%s] %s (size: %d)\n", 
                        (node->flags & VFS_DIRECTORY) ? "DIR " : "FILE", 
                        de->name, node->length);
                    // Since finddir_fs for tarfs/dev returns kmalloc'd nodes, 
                    // we must close them to avoid leaks.
                    close_fs(node);
                } else {
                    // Just print the name from dirent if node lookup fails
                    printf(" [????] %s\n", de->name);
                }
            }
        }
        clear_input_buffer();
        start_line = line;
        break;
    }

    case SYS_CAT:
    {
        const char *filename = (const char *)regs->ebx;
        uint32_t size = 0;
        char *data = tarfs_cat(filename, &size);
        if (data)
        {
            for (uint32_t i = 0; i < size; i++) putc(data[i]);
            printf("\n");
            clear_input_buffer();
            start_line = line;
        }
        else
        {
            printf("File not found: %s\n", filename);
        }
        break;
    }

    case SYS_PS:
        listProcesses();
        clear_input_buffer();
        start_line = line;
        break;

    case SYS_UPTIME:
        printf("time : %d:%d:%d --- System Uptime: %d ticks --- seconds: %d\n", clock_hours, clock_minutes, clock_seconds, (uint32_t)getTicks(), (uint32_t)getUptimeSeconds());
        clear_input_buffer();
        start_line = line;
        break;

    case SYS_REBOOT:
        printf("[KERNEL]: Rebooting system...\n");
        outPortB(0x64, 0xFE);
        break;

    case SYS_FREE:
    {
        uint32_t free = pmmGetFreeFrames();
        uint32_t total = pmmGetTotalFrames();
        printf("Memory Usage: %d / %d pages used (%d KB free)\n",
               total - free, total, (free * 4096) / 1024);
        clear_input_buffer();
        start_line = line;
        break;
    }

    case SYS_KILL:
    {
        const char *pid_str = (const char *)regs->ebx;
        int pid = atoi(pid_str);
        if (pid == currentTask->id) {
            printf("[KERNEL]: Task %d is killing itself.\n", pid);
            killTask(pid);
            return schedule(0);
        }
        killTask(pid);
        clear_input_buffer();
        start_line = line;
        break;
    }

    case SYS_EXEC:
    {
        const char *filename = (const char *)regs->ebx;
        int pid = run_program(filename);
        regs->eax = pid;
        break;
    }

    case SYS_HEAP:
        kmalloc_debug_dump();
        clear_input_buffer();
        start_line = line;
        break;

    case SYS_FIND_PID:
    {
        int pid = regs->ebx;
        regs->eax = sys_find_pid(pid);
        break;
    }

    case SYS_OPEN:
    {
        const char *path = (const char *)regs->ebx;
        uint32_t flags = regs->ecx;
        regs->eax = vfs_open(path, flags);
        break;
    }

    case SYS_CLOSE:
    {
        int fd = regs->ebx;
        regs->eax = vfs_close(fd);
        break;
    }

    case SYS_WRITE:
    {
        int fd = regs->ebx;
        uint8_t *buffer = (uint8_t *)regs->ecx;
        uint32_t size = regs->edx;
        regs->eax = vfs_write(fd, buffer, size);
        break;
    }

    case SYS_READ_VFS:
    {
        int fd = regs->ebx;
        uint8_t *buffer = (uint8_t *)regs->ecx;
        uint32_t size = regs->edx;
        regs->eax = vfs_read(fd, buffer, size);
        break;
    }

    case SYS_YIELD:
        return schedule((uint32_t)regs);

    case SYS_HELP:
        printf("Available commands:\n");
        printf("  help                    - Display this menu\n");
        printf("  clear                   - Clear the terminal screen\n");
        printf("  heap                    - Print live heap allocation maps\n");
        printf("  ls [path]               - List directory contents (e.g. ls /tarfs)\n");
        printf("  cat <filename>          - Read text contents of a file\n");
        printf("  exec <filename>         - Execute a program\n");
        printf("  free                    - To see memory page usage\n");
        printf("  uptime                  - see ticks since boot, time and seconds since boot\n");
        printf("  ps                      - List running process\n");
        printf("  reboot                  - Reboot the system\n");
        printf("  kill <PID>              - KIll/Stop process\n");
        clear_input_buffer();
        start_line = line;
        break;

    default:
        printf("BabsonOS: Unknown Syscall ID %d\n", syscall_id);
        break;
    }

    return (uint32_t)regs;
}

void sys_print(const char *message)
{
    register uint32_t a __asm__("eax") = SYS_PRINT;
    register const char *b __asm__("ebx") = message;
    __asm__ volatile("int $0x80" : : "r"(a), "r"(b) : "memory");
}

void sys_clear()
{
    register uint32_t a __asm__("eax") = SYS_CLEAR;
    __asm__ volatile("int $0x80" : : "r"(a));
}

void sys_exit()
{
    register uint32_t a __asm__("eax") = SYS_EXIT;
    __asm__ volatile("int $0x80" : : "r"(a));
}

void *irq_routines[16] = {0};

void irq_install_handler(int irq, void (*handler)(struct InterruptRegisters *r)) { irq_routines[irq] = handler; }
void irq_uninstall_handler(int irq) { irq_routines[irq] = 0; }

uint32_t irq_handler(struct InterruptRegisters *regs)
{
    void (*handler)(struct InterruptRegisters *regs) = irq_routines[regs->int_no - 32];
    if (handler) handler(regs);

    if (regs->int_no >= 40) outPortB(0xA0, 0x20);
    outPortB(0x20, 0x20);

    if (regs->int_no == 32) return schedule((uint32_t)regs);
    return (uint32_t)regs;
}
