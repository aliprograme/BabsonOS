#include "syscall.h"
#include "stdio.h"

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: cat <file>\n");
        return 1;
    }
    
    char *filename = argv[1];
    int fd = sys_open(filename, 0);
    if (fd < 0) {
        printf("cat: cannot open file\n");
        return 1;
    }

    char buf[1024];
    int bytes;
    while ((bytes = sys_read_vfs(fd, buf, 1024)) > 0) {
        for (int i = 0; i < bytes; i++) {
            putc(buf[i]);
        }
    }
    printf("\n");

    sys_close(fd);
    return 0;
}
