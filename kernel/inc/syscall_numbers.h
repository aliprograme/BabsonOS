#ifndef SYSCALL_NUMBERS_H
#define SYSCALL_NUMBERS_H

/* Core System Calls */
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

/* VFS / File System */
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

/* Networking - TCP/UDP Sockets */
#define SYS_SOCKET 31
#define SYS_CONNECT 32
#define SYS_SEND 33
#define SYS_RECV 34
#define SYS_BIND 35
#define SYS_LISTEN 36
#define SYS_ACCEPT 37
#define SYS_DNS_RESOLVE 38

/* Networking - ICMP Ping (new) */
#define SYS_PING_SEND 39
#define SYS_PING_RECV  40
#define SYS_KBHIT      41
#define SYS_MMAP       42
#define SYS_LSEEK      43
#define SYS_GET_DEV_SIZE 44
#define SYS_GET_TICKS    45
#define SYS_THREAD_CREATE 46
#define SYS_THREAD_EXIT   47
#define SYS_MUTEX_CREATE  48
#define SYS_MUTEX_LOCK    49
#define SYS_MUTEX_UNLOCK  50
#define SYS_MUTEX_DESTROY 51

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

#endif
