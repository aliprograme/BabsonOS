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
#include "mbr.h" 
#include "dev.h" 

// -------------------------------------------------------------------------
// CRITICAL: Include the network header here, completely clear of function scopes
// -------------------------------------------------------------------------
#include "e1000.h"

RTC_Time time;

// Forward declarations at the global scope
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
    printf("Time: %d:%d:%d\n", time.hour + 1, time.minute, time.second); 

    clock_seconds = time.second;
    clock_minutes = time.minute;
    clock_hours = time.hour + 1;

    initMemory(mem_upper_bytes, physicalAllocStart);

    // 4. Kernel Dynamic Memory Allocator Sizing
    kmallocInit(0x100000);

    // 5. Context Execution Scheduling Engine
    initScheduler();
    pci_scan_bus();

    // 6. Virtual File System Layer Framing
    vfs_init();
    init_dev_vfs(); 

    // 7. Temporary RAMDisk Storage Allocation
    extern fs_node_t *init_ramdisk_vfs(void);
    vfs_mkdir("/tmp");
    vfs_mount_to("/tmp", init_ramdisk_vfs());

    // 8. Legacy Multiboot Read-Only Boot Ramdisk Parsing (TARFS)
    if (ramdisk_phys_start != 0)
    {
        initTarfs(ramdisk_phys_start, ramdisk_phys_end);
        vfs_mkdir("/tarfs");
        vfs_mount_to("/tarfs", init_tarfs_vfs());
    }
    else
    {
        printf("[TARFS WARNING]: No multiboot ramdisk module detected!\n");
    }

    // 9. Hardware Controller Initialization & Partition Subsystem Registration
    ata_init(); 

    block_device_t *primary_master = ata_get_device(0);
    if (primary_master)
    {
        vfs_register_block_device("hda", primary_master);
        block_scan_partitions(primary_master, "hda");
    }

    // 10. Verification Allocations
    int vga_fd = vfs_open("/dev/vga", 0);
    (void)vga_fd;

    int *array = (int *)kcalloc(250, sizeof(int));
    if (array != NULL)
    {
        kfree(array);
    }

    // 11. Arm interrupts BEFORE dropping down to user-space execution
    update_start_line();
    clear_input_buffer();
    redraw_line();

    printf("[KERNEL]: Arming hardware interrupt system flags...\n");
    __asm__ __volatile__("sti");

    printf("[KERNEL]: Transitioning to Ring 3 (User Space) for 'init'...\n");
    run_program("/tarfs/init");

    // Primary Task 0 Fallback idle supervisor loop
    while (1)
    {
        __asm__ __volatile__("hlt");
    }
} // <--- RE-VERIFY THIS CLOSING BRACE!