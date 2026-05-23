#include "vga.h"
#include "stdint.h"
#include "gdt/gdt.h"
#include "idt.h"
#include "timer.h"
#include "kmalloc.h"
#include "stdio.h"
#include "keyboard.h"
#include "multiboot.h"
#include "memory.h"
#include "util.h"
#include "input.h"
#include "tarfs.h"
#include "task.h"
#include "exec.h"
#include "rtc.h"

// A simple separate task function to run concurrently with your shell
// Create a global variable we can inspec

RTC_Time time;

void background_worker(void)
{
    volatile uint32_t worker_total_loops = 0;
    while (1)
    {
        worker_total_loops++; // Constantly spin and increment

        // Keep your flashing indicator too
        if (worker_total_loops % 5000000 == 0)
        {
            volatile char *vga = (volatile char *)0xC00B8000;
            vga[68 * 2] = (vga[68 * 2] == '*') ? ' ' : '*';
            vga[(68 * 2) + 1] = 0x0E;
        }
    }
}

void background_worker_two(void)
{
    volatile uint32_t counter = 0;
    while (1)
    {
        counter++;
        if (counter % 7000000 == 0)
        { // Different speed
            // Write an exclamation point next to the star
            volatile char *vga = (volatile char *)0xC00B8000;
            vga[66 * 2] = (vga[66 * 2] == '!') ? ' ' : '!';
            vga[(66 * 2) + 1] = 0x0F; // Bright white
        }
    }
}

void kernel_main(uint32_t magic, struct multiboot_info *bootInfo);

void kernel_main(uint32_t magic, struct multiboot_info *bootInfo)
{
    (void)magic;

    initGdt();
    Reset();
    printf("\n");
    printf("             ################################\n");
    printf("           ###                              ##\n");
    printf("         #####     WELCOME TO BABSON OS      #\n");
    printf("       #######                               #\n");
    printf("       #     #                               #\n");
    printf("       #     #                               #############\n");
    printf("       #     #                               #             #\n");
    printf("       #######   #######                     #   #######   #\n");
    printf("           ###  #       #                    #  #       #  #\n");
    printf("             # #         #                   # #         # #\n");
    printf("             # #        # #################### #        #\n");
    printf("                 #######                         #######\n");
    initIdt();
    update_start_line();
    redraw_line();
    initTimer();
    initKeyboard();

    uint32_t mem_upper_bytes = bootInfo->mem_upper * 1024;
    uint32_t physicalAllocStart;
    uint32_t ramdisk_phys_start = 0;
    uint32_t ramdisk_phys_end = 0;

    if (bootInfo->mods_count > 0)
    {
        ramdisk_phys_start = *(uint32_t *)(bootInfo->mods_addr);
        ramdisk_phys_end = *(uint32_t *)(bootInfo->mods_addr + 4);
        physicalAllocStart = (ramdisk_phys_end + 0xFFF) & ~0xFFF;
    }
    else
    {
        extern uint32_t _kernel_end;
        physicalAllocStart = ((uint32_t)&_kernel_end - 0xC0000000 + 0xFFF) & ~0xFFF;
    }

    rtcRead(&time);

    printf(
        "Time: %d:%d:%d\n",
        time.hour +1, // Adjust for timezone (UTC+1 for Babson)
        time.minute,
        time.second
    );

    clock_seconds = time.second;
    clock_minutes = time.minute;
    clock_hours   = time.hour + 1; // Adjust for timezone (UTC+1 for Babson)

    initMemory(mem_upper_bytes, physicalAllocStart);

    kmallocInit(0x100000);
    printf("[HEAP]: Kernel heap initialized with 1 MiB storage.\n");

    if (ramdisk_phys_start != 0)
    {
        initTarfs(ramdisk_phys_start, ramdisk_phys_end);
    }
    else
    {
        printf("[TARFS WARNING]: No multiboot ramdisk module detected!\n");
    }

    int *array = (int *)kcalloc(250, sizeof(int));
    if (array != NULL)
    {
        printf("[HEAP]: Verification array successfully allocated and zeroed.\n");
        kfree(array);
    }

    uint32_t physA = pmmAllocPageFrame();
    uint32_t physB = pmmAllocPageFrame();
    uint32_t virtA = 0xD0000000;
    uint32_t virtB = 0xD0001000;

    memMapPage(virtA, physA, PAGE_FLAG_WRITE);
    memMapPage(virtB, physB, PAGE_FLAG_WRITE);

    volatile uint32_t *ptrA = (volatile uint32_t *)virtA;
    volatile uint32_t *ptrB = (volatile uint32_t *)virtB;
    *ptrA = 0xDEADBEEF;
    *ptrB = 0xCAFEBABE;

    if (*ptrA == 0xDEADBEEF && *ptrB == 0xCAFEBABE)
    {
        printf("[PAGING CHECK]: Success! 4 KiB isolating pages confirmed.\n");
    }
    else
    {
        printf("[PAGING CHECK]: FAILED! Pages are overlapping.\n");
    }

    // Initialize the scheduler system
    initScheduler();

    // Create a background parallel task thread (stays in Ring 0)
    // void* task1add = createTask(background_worker);
    // void* task2add = createTask(background_worker_two);

    printf("[KERNEL]: Transitioning to Ring 3 (User Space) for 'init'...\n");
    run_program("init"); 
    

    update_start_line();
    clear_input_buffer();
    redraw_line();

    // Re-enable hardware interrupts on the CPU core explicitly before dropping into the loop
    __asm__ __volatile__("sti");

    // This thread becomes the primary "Task 0" shell executor!
    while (1)
    {
        // Check for non-destructive keyboard entry states asynchronously
        __asm__ __volatile__("hlt");
    }
}