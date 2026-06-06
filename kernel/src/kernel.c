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
#include "serial.h"
#include "e1000.h"
#include "framebuffer.h"
#include "console.h"

RTC_Time time;

extern void pci_scan_bus(void);

void kernel_main(uint32_t magic, struct multiboot_info *bootInfo)
{
    (void)magic;

    if ((uint32_t)bootInfo < KERNEL_START) {
        bootInfo = (struct multiboot_info *)((uint32_t)bootInfo + KERNEL_START);
    }

    serial_init();

    // 1. Fundamental CPU & Core Hardware Configuration
    initGdt();
    Reset();
    initIdt();
    
    // 2. Multiboot Module Calculations & Memory Management Mapping
    uint32_t mem_upper_bytes = bootInfo->mem_upper * 1024;
    uint32_t physicalAllocStart;
    uint32_t ramdisk_phys_start = 0;
    uint32_t ramdisk_phys_end = 0;

    if (bootInfo->mods_count > 0)
    {
        uint32_t mods_addr_virt = bootInfo->mods_addr;
        if (mods_addr_virt < KERNEL_START) mods_addr_virt += KERNEL_START;

        ramdisk_phys_start = *(uint32_t *)mods_addr_virt;
        ramdisk_phys_end   = *(uint32_t *)(mods_addr_virt + 4);
        physicalAllocStart = (ramdisk_phys_end + 0xFFF) & ~0xFFF;
    }
    else
    {
        extern uint32_t _kernel_end;
        physicalAllocStart = ((uint32_t)&_kernel_end - KERNEL_START + 0xFFF) & ~0xFFF;
    }

    initMemory(mem_upper_bytes, physicalAllocStart);

    // 4. Kernel Dynamic Memory Allocator Sizing
    kmallocInit(0x100000);

    // 4.5 Initialize Framebuffer and Console EARLY
    fb_init(bootInfo);
    fb_map(); 
    console_init();

    // 3. Real Time Clock Reporting
    rtcRead(&time);
    printf("BabsonOS Booting...\nTime: %d:%d:%d\n", time.hour + 1, time.minute, time.second);

    clock_seconds = time.second;
    clock_minutes = time.minute;
    clock_hours = time.hour + 1;

    // 5. Context Execution Scheduling Engine
    initScheduler();
    pci_scan_bus();

    // 5.5 Network Stack Initialization (Post-PCI)
    extern void udp_init(void);
    extern void udp_bind(uint16_t port, void *handler);
    extern void udp_echo_service(void *data, uint16_t len, uint32_t src_ip, uint16_t src_port);
    extern void tcp_init(void);
    extern void tcp_listen(uint16_t port, void *on_data, void *on_close);
    extern void http_on_data(int sock, uint8_t *data, uint32_t len);
    extern void http_on_close(int sock);
    extern void ksocket_init(void);
    extern void dns_init(void);

    udp_init();
    udp_bind(1234, udp_echo_service);
    tcp_init();
    tcp_listen(80, http_on_data, http_on_close);
    ksocket_init();
    dns_init();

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

    // 9. Post-discovery Block Device Scanning (e.g. partitions on hda)
    block_device_t *primary_master = ata_get_device();
    if (primary_master && primary_master->total_sectors > 0)
    {
        vfs_register_block_device("hda", primary_master);
        block_scan_partitions(primary_master, "hda");
    }

    initTimer();
    initKeyboard();

    // Final sync and prep
    update_start_line();
    clear_input_buffer();
    redraw_line();

    printf("[KERNEL]: Arming hardware interrupt system flags...\n");
    __asm__ __volatile__("sti");

    printf("[KERNEL]: Transitioning to Ring 3 (User Space) for 'init'...\n");
    run_program("/tarfs/init");

    while (1)
    {
        __asm__ __volatile__("hlt");
    }
}
