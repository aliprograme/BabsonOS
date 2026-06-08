#include "stdint.h"

#define O_RDONLY 0
#define O_RDWR   0

extern int sys_open(const char* path, int flags);
extern int sys_write(int fd, const void* buf, int size);
extern int sys_read(int fd, char* buf, int size);
extern int sys_close(int fd);
extern void sys_print(const char* str);
extern int sys_touch(const char* path);

int main(int argc, char **argv) {
    if (argc < 3) {
        sys_print("Usage: cp <source> <dest>\n");
        return -1;
    }

    const char *src_path = argv[1];
    const char *dest_path = argv[2];

    int fd_src = sys_open(src_path, O_RDONLY);
    if (fd_src < 0) {
        sys_print("cp: cannot open source file: ");
        sys_print(src_path);
        sys_print("\n");
        return -1;
    }

    // Use sys_touch instead of sys_create as sys_create was redirected to ramdisk only in syscall.c
    sys_touch(dest_path);
    
    int fd_dest = sys_open(dest_path, O_RDWR);
    if (fd_dest < 0) {
        sys_print("cp: cannot open destination file: ");
        sys_print(dest_path);
        sys_print("\n");
        sys_close(fd_src);
        return -1;
    }

    static char buffer[8192];
    int bytes_read;
    int total_copied = 0;
    while ((bytes_read = sys_read(fd_src, buffer, sizeof(buffer))) > 0) {
        int written = sys_write(fd_dest, buffer, bytes_read);
        if (written < 0) {
            sys_print("cp: write error\n");
            break;
        }
        total_copied += written;
    }

    sys_close(fd_src);
    sys_close(fd_dest);

    return 0;
}
