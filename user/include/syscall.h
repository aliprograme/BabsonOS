#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

// ---------------- SYSCALL IDS ----------------
#define SYS_PRINT      0
#define SYS_CLEAR      1
#define SYS_READ       2
#define SYS_EXIT       3

#define SYS_LS         4
#define SYS_CAT        5
#define SYS_PS         6
#define SYS_UPTIME     7
#define SYS_REBOOT     8
#define SYS_FREE       9
#define SYS_KILL       10
#define SYS_EXEC       11
#define SYS_HEAP       12
#define SYS_HELP       13
#define SYS_FIND_PID   14
#define SYS_YIELD      15
#define SYS_WAIT       16

#define SYS_OPEN       17
#define SYS_CLOSE      18
#define SYS_WRITE      19
#define SYS_READ_VFS   20
#define SYS_FORK       21
#define SYS_READDIR    22
#define SYS_DUP2       23
#define SYS_PIPE       24
#define SYS_MOUNT      28
#define SYS_UMOUNT     29
#define SYS_SOCKET      31
#define SYS_CONNECT     32
#define SYS_SEND        33
#define SYS_RECV        34
#define SYS_BIND        35
#define SYS_LISTEN      36
#define SYS_ACCEPT      37
#define SYS_DNS_RESOLVE 38


// ---------------- BASIC I/O ----------------
void sys_print(const char* str);
void sys_clear();
void sys_exit();

int sys_read(int fd, char* buf, int size);

// ---------------- FILE / VFS ----------------
int sys_ls(const char* path);
int sys_cat(const char* filename);

int sys_open(const char* path, int flags);
int sys_close(int fd);
int sys_write(int fd, const void* buf, int size);
int sys_read_vfs(int fd, void* buf, int size);
int sys_readdir(int fd, void* dirent_buf, int index);
int sys_dup2(int oldfd, int newfd);
int sys_pipe(int pipefd[2]);
void* sys_sbrk(int increment);
int sys_mkdir(const char* path);
int sys_touch(const char* path);
int sys_create(const char* path);
int sys_mount(const char *source,const char *target,const char *fs);
int sys_umount(const char *target);

// ---------------- PROCESS ----------------
int sys_exec(const char* path);
int sys_fork();
int sys_kill(int pid);
int sys_find_pid(int pid);

void sys_ps();
void sys_yield();
int sys_wait(int pid);

// ---------------- SYSTEM ----------------
void sys_clear();
void sys_reboot();
void sys_uptime();
void sys_free();
void sys_heap();
void sys_help();

// Network syscalls
int      sys_socket(int domain, int type, int protocol);
int      sys_connect(int sockfd, unsigned int dst_ip, unsigned short dst_port);
int      sys_bind(int sockfd, unsigned short local_port);
int      sys_listen(int sockfd);
int      sys_send(int sockfd, const void *data, int len);
int      sys_recv(int sockfd, void *buf, int max_len);
int      sys_dns_resolve(const char *hostname, unsigned int *out_ip);

// ---------------- GFX ----------------
#define SYS_GFX_PIXEL   60
#define SYS_GFX_LINE    61
#define SYS_GFX_RECT    62
#define SYS_GFX_CIRCLE  63
#define SYS_GFX_BMP     64

typedef unsigned int color_t;

void sys_gfx_pixel(int x, int y, color_t color);
void sys_gfx_line(int x0, int y0, int x1, int y1, color_t color);
void sys_gfx_rect(int x, int y, int w, int h, color_t color, int filled);
void sys_gfx_circle(int x0, int y0, int radius, color_t color, int filled);
int  sys_gfx_bmp(const char* filename, int x, int y);

// Convenience constants matching POSIX (userspace only)
#define AF_INET     2
#define SOCK_STREAM 1
#define SOCK_DGRAM  2



#endif