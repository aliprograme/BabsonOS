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
#include "fat16.h"
#include "block.h"
#include "ata.h"
#include "vfs.h"
#include "ext2.h"
#include "mbr.h" // Added to gain access to block_scan_partitions
#include "dev.h" // Added to reference devfs interfaces cleanly
#include "e1000.h"

RTC_Time time;

extern void pci_scan_bus(void);

void kernel_main(uint32_t magic, struct multiboot_info *bootInfo);

void kernel_main(uint32_t magic, struct multiboot_info *bootInfo)
{
    (void)magic;

    // 1. Fundamental CPU & Core Hardware Configuration
    initGdt();
    Reset();
    initIdt();
    update_start_line();
    redraw_line();
    initTimer();
    initKeyboard();

    // 2. Multiboot Module Calculations & Memory Management Mapping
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

    // 3. Real Time Clock Reporting
    rtcRead(&time);
    printf("Time: %d:%d:%d\n", time.hour + 1, time.minute, time.second); // UTC+1 Alignment

    clock_seconds = time.second;
    clock_minutes = time.minute;
    clock_hours = time.hour + 1;

    initMemory(mem_upper_bytes, physicalAllocStart);

    // 4. Kernel Dynamic Memory Allocator Sizing
    kmallocInit(0x100000);
    // printf("[HEAP]: Kernel heap initialized with 1 MiB storage.\n");

    // 5. Context Execution Scheduling Engine
    // CRITICAL: Initialize the scheduler BEFORE any VFS calls,
    // because VFS operations (like vfs_open) access currentTask->fd_table..
    initScheduler();
    pci_scan_bus();

    // 6. Virtual File System Layer Framing
    vfs_init();
    init_dev_vfs(); // Maps /dev root directory layout, sets up vga, keyboard, console

    // 7. Temporary RAMDisk Storage Allocation
    extern fs_node_t *init_ramdisk_vfs(void);
    vfs_mkdir("/tmp");
    vfs_mount_to("/tmp", init_ramdisk_vfs());
    // printf("[VFS]: RAMDisk mounted at /tmp.\n");

    // 8. Legacy Multiboot Read-Only Boot Ramdisk Parsing (TARFS)
    if (ramdisk_phys_start != 0)
    {
        initTarfs(ramdisk_phys_start, ramdisk_phys_end);
        vfs_mkdir("/tarfs");
        vfs_mount_to("/tarfs", init_tarfs_vfs());
        // printf("[VFS]: TARFS mounted at /tarfs.\n");
    }
    else
    {
        printf("[TARFS WARNING]: No multiboot ramdisk module detected!\n");
    }

    // 9. Hardware Controller Initialization & Partition Subsystem Registration
    ata_init(); // Detects storage geometry controllers and spins up IDE channels

    // Fetch the primary master IDE channel device initialized inside your ATA module
    // Note: Adjust the symbol identifier name matching your native ata.c declarations (e.g., ata_get_device(0))
    block_device_t *primary_master = ata_get_device(0);
    if (primary_master)
    {
        // Register the raw block target node into devfs as /dev/hda
        vfs_register_block_device("hda", primary_master);

        // Scan its layout at sector 0 to automatically spin out /dev/hda1, /dev/hda2, etc.
        block_scan_partitions(primary_master, "hda");
    }

    // 10. Verification Allocations & Baseline Descriptors Configuration
    int vga_fd = vfs_open("/dev/vga", 0);
    if (vga_fd != -1)
    {
        // printf("[VFS]: /dev/vga opened as FD %d\n", vga_fd);
    }

    int *array = (int *)kcalloc(250, sizeof(int));
    if (array != NULL)
    {
        // printf("[HEAP]: Verification array successfully allocated and zeroed.\n");
        kfree(array);
    }

    // 11. Drop Execution Primitives Safely down to Privilege Ring 3 Execution
    printf("[KERNEL]: Transitioning to Ring 3 (User Space) for 'init'...\n");
    run_program("/tarfs/init");

    update_start_line();
    clear_input_buffer();
    redraw_line();

    // printf("\n--- STARTING INTERRUPT DIAGNOSTIC CHECKS ---\n");

    // // TEST 1: Test your software interrupt gate
    // debug_trigger_e1000_interrupt_soft();

    // // Give it a brief moment to print or process
    // for(volatile int i = 0; i < 5000000; i++);

    // // TEST 2: Test if QEMU's e1000 hardware block is talking to your PIC
    // debug_trigger_e1000_via_nic();

    // printf("--- DIAGNOSTIC CHECKS COMPLETE ---\n\n");

    // Re-enable hardware interrupts on the CPU core explicitly before dropping into the loop
    __asm__ __volatile__("sti");

    // This thread becomes the primary "Task 0" idle loop supervisor
    while (1)
    {
        // e1000_poll_once();
        __asm__ __volatile__("hlt");
    }
}