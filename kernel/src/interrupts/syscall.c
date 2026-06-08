#include "syscall.h"
#include "syscall_numbers.h"
#include "idt.h"
#include "util.h"
#include "vga.h"
#include "vfs.h"
#include "block.h"
#include "task.h"
#include "timer.h"
#include "memory.h"
#include "exec.h"
#include "kmalloc.h"
#include "stdio.h"
#include "sys_mount.h"
#include "ksocket.h"
#include "dns.h"
#include "console.h"
#include "framebuffer.h"
#include "input.h"
#include "gfx.h"
#include "sync.h"
#include "kping.h"
#include "keyboard_buffer.h"

extern volatile bool line_ready;
extern uint16_t line;
extern int start_line;
extern void redraw_line();
extern void clear_input_buffer();
extern void process_command(char *cmd);
extern char *get_input_buffer();
extern char *tarfs_cat(const char *filename, uint32_t *out_size);
extern void tarfs_list_files(void);

// =============================================================================
// SAFE COPY FROM USER (basic inline implementation)
// =============================================================================

static inline int copy_from_user(void *dst, const void *src, uint32_t max_len)
{
    const uint8_t *s = (const uint8_t *)src;
    uint8_t *d = (uint8_t *)dst;
    uint32_t i;
    for (i = 0; i < max_len; i++)
    {
        d[i] = s[i];
        if (s[i] == '\0')
            break;
    }
    if (i >= max_len)
        d[max_len - 1] = '\0';
    return (int)i;
}

static inline void copy_to_user(void *dst, const void *src, uint32_t len)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (uint32_t i = 0; i < len; i++)
        d[i] = s[i];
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
        update_start_line();
        break;
    }

    case SYS_CLEAR:
        if (fb_is_initialized())
        {
            console_clear();
        }
        else
        {
            Reset();
        }
        clear_input_buffer();
        update_start_line();
        break;

    case SYS_READ:
    {
        int fd = regs->ebx;
        uint8_t *buffer = (uint8_t *)regs->ecx;
        uint32_t size = regs->edx;
        regs->eax = vfs_read(fd, buffer, size);
        break;
    }

    case SYS_EXIT:
        // printf("[KERNEL]: Task gracefully requested termination via Syscall.\n");
        killTask(currentTask->id);
        return schedule(0);

    case SYS_LS:
    {
        const char *path = (const char *)regs->ebx;
        fs_node_t *dir = fs_root;

        if (path && path[0] != '\0')
            dir = vfs_lookup(path);

        if (!dir || !(dir->flags & VFS_DIRECTORY))
        {
            printf("[VFS]: Directory not found: %s\n", path ? path : "/");
        }
        else
        {
            printf("Contents of %s:\n", path ? path : "/");
            for (int i = 0;; i++)
            {
                struct dirent *de = readdir_fs(dir, i);
                if (!de)
                    break;

                fs_node_t *node = finddir_fs(dir, de->name);
                if (node)
                {
                    printf(" [%s] %s (size: %d)\n",
                           (node->flags & VFS_DIRECTORY) ? "DIR " : "FILE",
                           de->name, node->length);
                    close_fs(node);
                }
                else
                {
                    printf(" [????] %s\n", de->name);
                }
            }
        }
        clear_input_buffer();
        update_start_line();
        break;
    }

    case SYS_CAT:
    {
        const char *filename = (const char *)regs->ebx;
        uint32_t size = 0;
        char *data = tarfs_cat(filename, &size);
        if (data)
        {
            for (uint32_t i = 0; i < size; i++)
                putc(data[i]);
            printf("\n");
            clear_input_buffer();
            update_start_line();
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
        update_start_line();
        break;

    case SYS_UPTIME:
        printf("time : %d:%d:%d --- System Uptime: %d ticks --- seconds: %d\n",
               clock_hours, clock_minutes, clock_seconds,
               (uint32_t)getTicks(), (uint32_t)getUptimeSeconds());
        clear_input_buffer();
        update_start_line();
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
        update_start_line();
        break;
    }

    case SYS_KILL:
    {
        int pid = regs->ebx;
        if (pid == currentTask->id)
        {
            printf("[KERNEL]: Task %d is killing itself.\n", pid);
            killTask(pid);
            return schedule(0);
        }
        killTask(pid);
        clear_input_buffer();
        update_start_line();
        break;
    }

    case SYS_FORK:
        regs->eax = sys_fork(regs);
        break;

    case SYS_WAIT:
    {
        int pid = regs->ebx;
        if (sys_find_pid(pid))
        {
            task_sleep(&currentTask->child_wait_queue);
            // We'll be woken up when a child dies. 
            // We need to re-check if the specific PID we want is gone.
            // Adjust EIP to retry this syscall after wake up.
            regs->eip -= 2; 
            return schedule((uint32_t)regs);
        }
        regs->eax = 0;
        break;
    }

    case SYS_EXEC:
    {
        const char *cmdline = (const char *)regs->ebx;
        if (exec_current_task(cmdline, regs) == 0)
            return (uint32_t)regs;
        regs->eax = -1;
        break;
    }

    case SYS_HEAP:
        kmalloc_debug_dump();
        clear_input_buffer();
        update_start_line();
        break;

    case SYS_FIND_PID:
    {
        int pid = regs->ebx;
        printf("systemd finding PID %d \n", pid);
        regs->eax = sys_find_pid(pid);
        break;
    }

    case SYS_OPEN:
    {
        const char *path = (const char *)regs->ebx;
        uint32_t flags = regs->ecx;
        int fd = vfs_open(path, flags);
        // printf("FD = %d \n", fd);
        regs->eax = fd;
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

    case SYS_READDIR:
    {
        int fd = regs->ebx;
        struct dirent *user_de = (struct dirent *)regs->ecx;
        int index = regs->edx;

        if (fd < 0 || fd >= MAX_FILES_PER_PROCESS || !currentTask->fd_table[fd])
        {
            regs->eax = -1;
            break;
        }

        struct dirent *de = readdir_fs(currentTask->fd_table[fd]->node, index);
        if (de)
        {
            memcpy(user_de, de, sizeof(struct dirent));
            regs->eax = 1;
        }
        else
        {
            regs->eax = 0;
        }
        break;
    }

    case SYS_DUP2:
    {
        int oldfd = regs->ebx;
        int newfd = regs->ecx;

        if (oldfd < 0 || oldfd >= MAX_FILES_PER_PROCESS || !currentTask->fd_table[oldfd])
        {
            regs->eax = -1;
            break;
        }
        if (newfd < 0 || newfd >= MAX_FILES_PER_PROCESS)
        {
            regs->eax = -1;
            break;
        }

        if (newfd == oldfd)
        {
            regs->eax = newfd;
            break;
        }

        if (currentTask->fd_table[newfd])
            vfs_close(newfd);

        currentTask->fd_table[newfd] = currentTask->fd_table[oldfd];
        currentTask->fd_table[newfd]->ref_count++;
        regs->eax = newfd;
        break;
    }

    case SYS_YIELD:
        return schedule((uint32_t)regs);

    case SYS_PIPE:
    {
        int *pipefd = (int *)regs->ebx;
        regs->eax = sys_pipe(pipefd);
        break;
    }

    case SYS_SBRK:
    {
        int increment = (int)regs->ebx;
        uint32_t old_heap_end = currentTask->heap_end;
        uint32_t new_heap_end = old_heap_end + increment;

        // Prevent heap from growing into kernel space or overflowing
        if (new_heap_end >= 0xC0000000 || (increment > 0 && new_heap_end < old_heap_end))
        {
            regs->eax = 0xFFFFFFFF; // -1
            break;
        }

        if (increment > 0)
        {
            // Map any pages that are needed but not yet mapped
            for (uint32_t addr = (old_heap_end & ~0xFFF); addr < new_heap_end; addr += 4096)
            {
                if (!memIsMapped(addr))
                {
                    uint32_t phys = pmmAllocPageFrame();
                    if (phys == 0)
                    {
                        // Out of memory! 
                        // In a real OS we'd undo previous mappings here.
                        regs->eax = 0xFFFFFFFF;
                        goto sbrk_done;
                    }
                    memMapPage(addr, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
                }
            }
        }

        currentTask->heap_end = new_heap_end;
        regs->eax = old_heap_end;
    sbrk_done:
        break;
    }

    case SYS_CREATE:
    {
        const char *path = (const char *)regs->ebx;
        bool is_tmp = (path[0] == '/' && path[1] == 't' && path[2] == 'm' && path[3] == 'p' && path[4] == '/');

        if (is_tmp)
            regs->eax = ramdisk_create(path + 5);
        else
            regs->eax = -1;
        break;
    }

    case SYS_MKDIR:
    {
        const char *path = (const char *)regs->ebx;
        regs->eax = vfs_mkdir(path);
        break;
    }

    case SYS_TOUCH:
    {
        const char *path = (const char *)regs->ebx;
        regs->eax = vfs_touch(path);
        break;
    }

    case SYS_MOUNT:
        regs->eax = sys_mount_handler(
            (char *)regs->ebx,
            (char *)regs->ecx,
            (char *)regs->edx);
        break;

        // =============================================================================
        // NETWORKING SYSCALLS — WITH USER↔KERNEL COPY BOUND CHECKING.
        // =============================================================================

    case SYS_SOCKET:
    {
        int domain = (int)regs->ebx;
        int type = (int)regs->ecx;
        int protocol = (int)regs->edx;

        int ksock_id = ksocket_create(domain, type, protocol);
        if (ksock_id < 0)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        int sock_fd = 100 + ksock_id;
        regs->eax = (uint32_t)sock_fd;
        break;
    }

    case SYS_CONNECT:
    {
        int sock_fd = (int)regs->ebx;
        uint32_t dst_ip = (uint32_t)regs->ecx;
        uint16_t dst_port = (uint16_t)regs->edx;

        int ksock_id = sock_fd - 100;
        regs->eax = (uint32_t)ksocket_connect(ksock_id, dst_ip, dst_port);
        break;
    }

    case SYS_SEND:
    {
        int sock_fd = (int)regs->ebx;
        const uint8_t *user_data = (const uint8_t *)regs->ecx;
        uint16_t len = (uint16_t)regs->edx;

        // Sanity limit: 4KB max per send
        if (len > 4096)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        // Copy data from userspace to kernel buffer
        uint8_t *kbuf = (uint8_t *)kmalloc(len);
        if (!kbuf)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        for (uint16_t i = 0; i < len; i++)
            kbuf[i] = user_data[i];

        int ksock_id = sock_fd - 100;
        int ret = ksocket_send(ksock_id, kbuf, len);
        regs->eax = (uint32_t)ret;

        kfree(kbuf);
        break;
    }

    case SYS_RECV:
    {
        int sock_fd = (int)regs->ebx;
        uint8_t *user_buf = (uint8_t *)regs->ecx;
        uint16_t max_len = (uint16_t)regs->edx;

        // Sanity limit: 16KB max per recv
        if (max_len > 16384)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        uint8_t *kbuf = (uint8_t *)kmalloc(max_len);
        if (!kbuf)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        int ksock_id = sock_fd - 100;
        int received = ksocket_recv(ksock_id, kbuf, max_len);

        if (received > 0)
        {
            for (int i = 0; i < received; i++)
                user_buf[i] = kbuf[i];
        }

        regs->eax = (uint32_t)received;
        kfree(kbuf);
        break;
    }

    case SYS_BIND:
    {
        int sock_fd = (int)regs->ebx;
        uint16_t local_port = (uint16_t)regs->ecx;

        int ksock_id = sock_fd - 100;
        regs->eax = (uint32_t)ksocket_bind(ksock_id, local_port);
        break;
    }

    case SYS_LISTEN:
    {
        int sock_fd = (int)regs->ebx;
        int ksock_id = sock_fd - 100;
        regs->eax = (uint32_t)ksocket_listen(ksock_id);
        break;
    }

    case SYS_DNS_RESOLVE:
    {
        const char *user_hostname = (const char *)regs->ebx;
        uint32_t *user_out_ip = (uint32_t *)regs->ecx;

        // COPY hostname from userspace to kernel buffer with bounds checking
        char khostname[256];
        int copied = copy_from_user(khostname, user_hostname, 255);

        // Validate: reject empty or unterminated strings
        if (copied <= 0 || copied >= 255)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        // Additional validation: DNS hostname max is 253 chars
        if (strlen(khostname) > 253)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        uint32_t ip = dns_resolve(khostname);

        // COPY result back to userspace
        if (user_out_ip)
            copy_to_user(user_out_ip, &ip, sizeof(uint32_t));

        regs->eax = (ip != 0) ? 0 : (uint32_t)-1;
        break;
    }

    case SYS_MMAP:
    {
        uint32_t addr = regs->ebx;
        uint32_t size = regs->ecx;
        // uint32_t flags = regs->edx; // Flags not yet used

        if (addr == 0)
        {
            if (currentTask->mmap_base == 0)
                currentTask->mmap_base = 0x80000000;
            addr = currentTask->mmap_base;
            currentTask->mmap_base += (size + 4095) & ~4095;
        }

        uint32_t start_page = addr & ~4095;
        uint32_t end_page = (addr + size + 4095) & ~4095;

        for (uint32_t p = start_page; p < end_page; p += 4096)
        {
            if (!memIsMapped(p))
            {
                uint32_t phys = pmmAllocPageFrame();
                if (phys == 0)
                {
                    regs->eax = 0xFFFFFFFF;
                    goto mmap_done;
                }
                memMapPage(p, phys, PAGE_FLAG_USER | PAGE_FLAG_WRITE);
            }
        }
        regs->eax = addr;
    mmap_done:
        break;
    }

    case SYS_LSEEK:
    {
        regs->eax = vfs_lseek((int)regs->ebx, (int)regs->ecx, (int)regs->edx);
        break;
    }

    case SYS_GET_DEV_SIZE:
    {
        const char *path = (const char *)regs->ebx;
        fs_node_t *node = vfs_lookup(path);
        if (node && (node->flags & 0x07) == VFS_BLOCKDEVICE) {
            block_device_t *dev = (block_device_t *)node->ptr;
            regs->eax = dev->total_sectors;
        } else {
            regs->eax = 0;
        }
        break;
    }
case SYS_GET_TICKS:
    regs->eax = (uint32_t)getTicks();
    break;

case SYS_THREAD_CREATE:
{
    void (*entry)(void) = (void (*)(void))regs->ebx;
    void *arg = (void *)regs->ecx;
    void *user_stack = (void *)regs->edx;
    regs->eax = sys_thread_create(entry, arg, user_stack);
    break;
}

case SYS_THREAD_EXIT:
    killTask(currentTask->id);
    return schedule(0);

case SYS_MUTEX_CREATE:
    regs->eax = sys_mutex_create();
    break;

    case SYS_MUTEX_LOCK:
    {
        uint32_t ret = sys_mutex_lock(regs->ebx, regs);
        if (ret > 0xFFFF) // It's an ESP (context switch)
            return ret;
        regs->eax = ret;
        break;
    }

case SYS_MUTEX_UNLOCK:
    regs->eax = sys_mutex_unlock(regs->ebx);
    break;

case SYS_MUTEX_DESTROY:
    regs->eax = sys_mutex_destroy(regs->ebx);
    break;

case SYS_HELP:

        printf("Available commands:\n");
        printf("  help                    - Display this menu\n");
        printf("  clear                   - Clear the terminal screen\n");
        printf("  heap                    - Print live heap allocation maps\n");
        printf("  ls [path]               - List directory contents\n");
        printf("  cat <filename>          - Read text contents of a file\n");
        printf("  exec <filename>         - Execute a program\n");
        printf("  bpm <cmd> [pkg]         - Babson Package Manager\n");
        printf("  free                    - To see memory page usage\n");
        printf("  uptime                  - See ticks since boot\n");
        printf("  ps                      - List running process\n");
        printf("  reboot                  - Reboot the system\n");
        printf("  kill <PID>              - Kill/Stop process\n");
        clear_input_buffer();
        update_start_line();
        break;

    case SYS_GFX_PIXEL:
        gfx_draw_pixel((int)regs->ebx, (int)regs->ecx, (color_t)regs->edx);
        break;

    case SYS_GFX_LINE:
    {
        struct
        {
            int x0, y0, x1, y1;
            color_t color;
        } *args = (void *)regs->ebx;
        gfx_draw_line(args->x0, args->y0, args->x1, args->y1, args->color);
        break;
    }

    case SYS_GFX_RECT:
    {
        struct
        {
            int x, y, w, h;
            color_t color;
            int filled;
        } *args = (void *)regs->ebx;
        if (args->filled)
            gfx_draw_rect_filled(args->x, args->y, args->w, args->h, args->color);
        else
            gfx_draw_rect(args->x, args->y, args->w, args->h, args->color);
        break;
    }

    case SYS_GFX_CIRCLE:
    {
        struct
        {
            int x0, y0, radius;
            color_t color;
            int filled;
        } *args = (void *)regs->ebx;
        if (args->filled)
            gfx_draw_circle_filled(args->x0, args->y0, args->radius, args->color);
        else
            gfx_draw_circle(args->x0, args->y0, args->radius, args->color);
        break;
    }

    case SYS_GFX_BMP:
        regs->eax = gfx_draw_bmp((const char *)regs->ebx, (int)regs->ecx, (int)regs->edx);
        break;

    case SYS_GFX_TEXT:
        gfx_draw_text((int)regs->ebx, (int)regs->ecx, (const char *)regs->edx, (color_t)regs->esi);
        break;

    case SYS_GFX_RECT_ROUNDED:
    {
        struct
        {
            int x, y, w, h, r;
            color_t color;
        } *args = (void *)regs->ebx;
        gfx_draw_rect_rounded(args->x, args->y, args->w, args->h, args->r, args->color);
        break;
    }

    case SYS_GFX_GRADIENT:
    {
        struct
        {
            int x, y, w, h;
            color_t c1, c2;
        } *args = (void *)regs->ebx;
        gfx_draw_gradient_vertical(args->x, args->y, args->w, args->h, args->c1, args->c2);
        break;
    }

    case SYS_GFX_TRIANGLE:
    {
        struct
        {
            int x0, y0, x1, y1, x2, y2;
            color_t color;
            int filled;
        } *args = (void *)regs->ebx;
        if (args->filled)
            gfx_draw_triangle_filled(args->x0, args->y0,
                                     args->x1, args->y1,
                                     args->x2, args->y2, args->color);
        else
            gfx_draw_triangle(args->x0, args->y0,
                              args->x1, args->y1,
                              args->x2, args->y2, args->color);
        break;
    }

    case SYS_GFX_ELLIPSE:
    {
        struct
        {
            int cx, cy, rx, ry;
            color_t color;
            int filled;
        } *args = (void *)regs->ebx;
        if (args->filled)
            gfx_draw_ellipse_filled(args->cx, args->cy,
                                    args->rx, args->ry, args->color);
        else
            gfx_draw_ellipse(args->cx, args->cy,
                             args->rx, args->ry, args->color);
        break;
    }

    case SYS_GFX_ARC:
    {
        struct
        {
            int cx, cy, r;
            int start_deg, end_deg;
            int thickness;
            color_t color;
        } *args = (void *)regs->ebx;
        gfx_draw_arc(args->cx, args->cy, args->r,
                     args->start_deg, args->end_deg,
                     args->thickness, args->color);
        break;
    }

    case SYS_GFX_POLYGON:
    {
        /*
         * ebx → pointer to struct { int n; int pts[n*2]; color_t color; int filled; }
         * We copy up to POLY_MAX_VERTS*2 ints from user space for safety.
         */
        struct
        {
            int n;
            color_t color;
            int filled;
            int pts[64]; /* max 32 vertices */
        } *args = (void *)regs->ebx;

        int n = args->n;
        if (n < 3 || n > 32)
            break;

        if (args->filled)
            gfx_draw_polygon_filled(args->pts, n, args->color);
        else
            gfx_draw_polygon(args->pts, n, args->color);
        break;
    }

    case SYS_GFX_SHADOW_RECT:
    {
        struct
        {
            int x, y, w, h;
            int shadow_off;
            color_t shadow_color;
        } *args = (void *)regs->ebx;
        gfx_draw_shadow_rect(args->x, args->y, args->w, args->h,
                             args->shadow_off, args->shadow_color);
        break;
    }

    case SYS_GFX_BLEND_PIXEL:
    {
        int x = (int)regs->ebx;
        int y = (int)regs->ecx;
        color_t c = (color_t)regs->edx;
        uint8_t a = (uint8_t)(regs->esi & 0xFF);
        gfx_blend_pixel(x, y, c, a);
        break;
    }

    case SYS_GFX_FILL_SCREEN:
        gfx_fill_screen((color_t)regs->ebx);
        break;

    case SYS_GFX_HLINE:
    {
        int x = (int)regs->ebx;
        int y = (int)regs->ecx;
        int len = (int)regs->edx;
        color_t c = (color_t)regs->esi;
        gfx_draw_hline(x, y, len, c);
        break;
    }

    case SYS_GFX_VLINE:
    {
        int x = (int)regs->ebx;
        int y = (int)regs->ecx;
        int len = (int)regs->edx;
        color_t c = (color_t)regs->esi;
        gfx_draw_vline(x, y, len, c);
        break;
    }

    case SYS_PING_SEND:
    {
        uint32_t dst_ip = (uint32_t)regs->ebx;
        uint16_t id = (uint16_t)regs->ecx;
        uint16_t sequence = (uint16_t)regs->edx;
        const uint8_t *user_payload = (const uint8_t *)regs->esi;
        uint16_t payload_len = (uint16_t)regs->edi;

        /* Sanity limits */
        if (payload_len > 56)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        /* Copy payload from userspace */
        uint8_t kpayload[56];
        if (payload_len > 0 && user_payload)
        {
            for (uint16_t i = 0; i < payload_len; i++)
                kpayload[i] = user_payload[i];
        }

        int ret = ping_send_request(dst_ip, id, sequence,
                                    payload_len > 0 ? kpayload : NULL, payload_len);
        regs->eax = (uint32_t)ret;
        break;
    }

    case SYS_PING_RECV:
    {
        uint16_t id = (uint16_t)regs->ebx;
        uint16_t sequence = (uint16_t)regs->ecx;
        struct ping_reply *user_reply = (struct ping_reply *)regs->edx;
        uint32_t timeout_ms = (uint32_t)regs->esi;

        if (!user_reply)
        {
            regs->eax = (uint32_t)-1;
            break;
        }

        struct ping_reply kreply;
        memset(&kreply, 0, sizeof(struct ping_reply));

        int ret = ping_recv_reply(id, sequence, &kreply, timeout_ms);

        if (ret == 0)
        {
            /* Copy reply to userspace */
            copy_to_user(user_reply, &kreply, sizeof(struct ping_reply));
        }

        regs->eax = (uint32_t)ret;
        break;
    }

    case SYS_KBHIT:
        regs->eax = keyboard_buffer_has_data() ? 1 : 0;
        break;

    default:
        printf("BabsonOS: Unknown Syscall ID %d\n", syscall_id);
        break;
    }

    return (uint32_t)regs;
}
