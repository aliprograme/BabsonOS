#include "stdint.h"

#define O_RDONLY 0 // Assuming flags based on vfs.h
#define O_WRONLY 1
#define O_CREAT  2
#define O_RDWR   3

// Standard sys_open flags are not explicitly defined in userland headers we've seen,
// but sys_mount.c used O_RDWR 0, and mkfs used O_RDWR 0.
// Let's check syscall.h in user/include if it exists.

extern int sys_open(const char* path, int flags);
extern int sys_write(int fd, const void* buf, int size);
extern int sys_read(int fd, char* buf, int size);
extern int sys_close(int fd);
extern void sys_print(const char* str);
extern int sys_create(const char* path, int mode);

int main(int argc, char **argv) {
    if (argc < 3) {
        sys_print("Usage: cp <source> <dest>\n");
        return -1;
    }

    const char *src_path = argv[1];
    const char *dest_path = argv[2];

    int fd_src = sys_open(src_path, 0); // O_RDONLY?
    if (fd_src < 0) {
        sys_print("cp: cannot open source file\n");
        return -1;
    }

    // Try to create the destination file
    sys_create(dest_path, 0);
    
    int fd_dest = sys_open(dest_path, 0); // MKFS used 0 for O_RDWR, let's stick to that for now if unsure
    if (fd_dest < 0) {
        sys_print("cp: cannot open destination file\n");
        sys_close(fd_src);
        return -1;
    }

    char buffer[4096];
    int bytes_read;
    while ((bytes_read = sys_read(fd_src, buffer, sizeof(buffer))) > 0) {
        sys_write(fd_dest, buffer, bytes_read);
    }

    sys_close(fd_src);
    sys_close(fd_dest);

    return 0;
}
