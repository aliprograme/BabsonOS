#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#define SYS_PRINT 0
#define SYS_CLEAR 1
#define SYS_READ 2
#define SYS_EXIT 3
#define SYS_OPEN 17
#define SYS_CLOSE 18
#define SYS_WRITE 19
#define SYS_READ_VFS 20

void sys_print(const char* str);
void sys_clear();
void sys_exit();

#endif