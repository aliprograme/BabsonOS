// userland ls.c
#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "vfs.h"

int main(int argc, char **argv)
{
    // char *path = "/tarfs";
    char *path = "/";
    if (argc > 1) {
        path = argv[1];
    }

    int fd = sys_open(path, 0);
    if (fd < 0) {
        printf("ls: cannot open directory\n");
        return 1;
    }

    struct dirent de;
    memset(&de, 0, sizeof(struct dirent)); // Clear it
    int index = 0;
    while (sys_readdir(fd, &de, index++) == 1) {
        printf(de.name);
        printf("  ");
    }
    printf("\n");

    sys_close(fd);
    return 0;
}
