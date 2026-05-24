#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

// #define SYS_PRINT 0
// #define SYS_CLEAR 1
// #define SYS_READ 2
// #define SYS_EXIT 3
// #define SYS_LS 4
// #define SYS_CAT 5
// #define SYS_PS 6
// #define SYS_UPTIME 7
// #define SYS_REBOOT 8
// #define SYS_FREE 9
// #define SYS_KILL 10
// #define SYS_EXEC 11
// #define SYS_HEAP 12
// #define SYS_HELP 13
// #define SYS_FIND_PID 14
// #define SYS_YIELD 15
// #define SYS_WAIT 16
// #define SYS_OPEN 17
// #define SYS_CLOSE 18
// #define SYS_WRITE 19
// #define SYS_READ_VFS 20

void sys_print(const char* str);
void sys_clear();
void sys_exit();

int sys_read(char* buf, int size);
int sys_exec(const char* path);
int sys_find_pid(int pid);
void sys_yield();

int sys_open(const char* path, int flags);
int sys_close(int fd);
int sys_write(int fd, const void* buf, int size);
int sys_read_vfs(int fd, void* buf, int size);

#endif