#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#include "stdint.h"

/* ---------------- SYSCALL IDS ---------------- */
#define SYS_PRINT 0
#define SYS_CLEAR 1
#define SYS_READ 2
#define SYS_EXIT 3
#define SYS_LS 4
#define SYS_CAT 5
#define SYS_PS 6
#define SYS_UPTIME 7
#define SYS_REBOOT 8
#define SYS_FREE 9
#define SYS_KILL 10
#define SYS_EXEC 11
#define SYS_HEAP 12
#define SYS_HELP 13
#define SYS_FIND_PID 14
#define SYS_YIELD 15
#define SYS_WAIT 16
#define SYS_OPEN 17
#define SYS_CLOSE 18
#define SYS_WRITE 19
#define SYS_READ_VFS 20
#define SYS_FORK 21
#define SYS_READDIR 22
#define SYS_DUP2 23
#define SYS_PIPE 24
#define SYS_SBRK 25
#define SYS_MKDIR 26
#define SYS_CREATE 27
#define SYS_MOUNT 28
#define SYS_UMOUNT 29
#define SYS_TOUCH 30
#define SYS_GET_TICKS 45

/* Networking - TCP/UDP Sockets */
#define SYS_SOCKET 31
#define SYS_CONNECT 32
#define SYS_SEND 33
#define SYS_RECV 34
#define SYS_BIND 35
#define SYS_LISTEN 36
#define SYS_ACCEPT 37
#define SYS_DNS_RESOLVE 38

/* Networking - ICMP Ping */
#define SYS_PING_SEND 39
#define SYS_PING_RECV 40
#define SYS_KBHIT 41
#define SYS_MMAP 42
#define SYS_LSEEK 43

/* Graphics */
#define SYS_GFX_PIXEL 60
#define SYS_GFX_LINE 61
#define SYS_GFX_RECT 62
#define SYS_GFX_CIRCLE 63
#define SYS_GFX_BMP 64
#define SYS_GFX_TEXT 65
#define SYS_GFX_RECT_ROUNDED 66
#define SYS_GFX_GRADIENT 67

#define SYS_GFX_TRIANGLE 68
#define SYS_GFX_ELLIPSE 69
#define SYS_GFX_ARC 70
#define SYS_GFX_POLYGON 71
#define SYS_GFX_SHADOW_RECT 72
#define SYS_GFX_BLEND_PIXEL 73
#define SYS_GFX_FILL_SCREEN 74
#define SYS_GFX_HLINE 75
#define SYS_GFX_VLINE 76

/* ---------------- BASIC I/O ---------------- */
void sys_print(const char *str);
void sys_clear(void);
void sys_exit(void);
int sys_read(int fd, char *buf, int size);

/* ---------------- FILE / VFS ---------------- */
int sys_ls(const char *path);
int sys_cat(const char *filename);
int sys_open(const char *path, int flags);
int sys_close(int fd);
int sys_write(int fd, const void *buf, int size);
int sys_read_vfs(int fd, void *buf, int size);
int sys_readdir(int fd, void *dirent_buf, int index);
int sys_dup2(int oldfd, int newfd);
int sys_pipe(int pipefd[2]);
void *sys_sbrk(int increment);
int sys_mkdir(const char *path);
int sys_touch(const char *path);
int sys_create(const char *path);
int sys_mount(const char *source, const char *target, const char *fs);
int sys_umount(const char *target);
void *sys_mmap(void *addr, uint32_t length, uint32_t flags);
int sys_lseek(int fd, int offset, int whence);

/* ---------------- PROCESS ---------------- */
int sys_exec(const char *path);
int sys_fork(void);
int sys_kill(int pid);
int sys_find_pid(int pid);
void sys_ps(void);
void sys_yield(void);
int sys_wait(int pid);
int sys_kbhit(void);

/* ---------------- SYSTEM ---------------- */
void sys_reboot(void);
void sys_uptime(void);
void sys_free(void);
void sys_heap(void);
void sys_help(void);
uint32_t sys_get_ticks(void);

/* ---------------- THREADING ---------------- */
int sys_thread_create(void (*entry)(void *), void *arg, void *stack_top);
void sys_thread_exit(void);
int sys_mutex_create(void);
int sys_mutex_lock(int handle);
int sys_mutex_unlock(int handle);
int sys_mutex_destroy(int handle);

/* ---------------- NETWORKING ---------------- */
int sys_socket(int domain, int type, int protocol);
int sys_connect(int sockfd, unsigned int dst_ip, unsigned short dst_port);
int sys_bind(int sockfd, unsigned short local_port);
int sys_listen(int sockfd);
int sys_send(int sockfd, const void *data, int len);
int sys_recv(int sockfd, void *buf, int max_len);
int sys_dns_resolve(const char *hostname, unsigned int *out_ip);

/* Ping subsystem */
struct ping_reply
{
    unsigned int src_ip;
    unsigned short id;
    unsigned short sequence;
    unsigned int timestamp;
    unsigned short payload_len;
    unsigned char payload[56];
    int valid;
};

int sys_ping_send(unsigned int dst_ip, unsigned short id, unsigned short sequence,
                  const void *payload, unsigned short payload_len);
int sys_ping_recv(unsigned short id, unsigned short sequence,
                  struct ping_reply *reply, unsigned int timeout_ms);

/* ---------------- GFX ---------------- */
typedef unsigned int color_t;
void sys_gfx_pixel(int x, int y, color_t color);
void sys_gfx_line(int x0, int y0, int x1, int y1, color_t color);
void sys_gfx_rect(int x, int y, int w, int h, color_t color, int filled);
void sys_gfx_circle(int x0, int y0, int radius, color_t color, int filled);
void sys_gfx_circle_filled(int x0, int y0, int radius, color_t color);
void sys_gfx_bmp(const char *filename, int x, int y);
void sys_gfx_text(int x, int y, const char *str, color_t color);
void sys_gfx_rect_rounded(int x, int y, int w, int h, int r, color_t color);
void sys_gfx_gradient(int x, int y, int w, int h, color_t c1, color_t c2);
void sys_gfx_rect_filled(int x, int y, int w, int h, color_t color);

void sys_gfx_triangle(int x0, int y0, int x1, int y1, int x2, int y2,
                      color_t color, int filled);
void sys_gfx_ellipse(int cx, int cy, int rx, int ry,
                     color_t color, int filled);
void sys_gfx_arc(int cx, int cy, int r,
                 int start_deg, int end_deg,
                 int thickness, color_t color);
void sys_gfx_polygon(const int *pts, int n,
                     color_t color, int filled);
void sys_gfx_shadow_rect(int x, int y, int w, int h,
                         int shadow_off, color_t shadow_color);
void sys_gfx_blend_pixel(int x, int y, color_t color, int alpha);
void sys_gfx_fill_screen(color_t color);
void sys_gfx_hline(int x, int y, int len, color_t color);
void sys_gfx_vline(int x, int y, int len, color_t color);

/* Nice UI Colors */
#define COLOR_SKY_BLUE 0xFF87CEEB
#define COLOR_DEEP_BLUE 0xFF00008B
#define COLOR_DARK_GREY 0xFF555555
#define COLOR_LIGHT_BLUE 0xFFADD8E6
#define COLOR_PURPLE 0xFF800080

/* POSIX-like constants */
#define AF_INET 2
#define SOCK_STREAM 1
#define SOCK_DGRAM 2

#endif
