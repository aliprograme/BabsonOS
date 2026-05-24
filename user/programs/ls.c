#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "vfs.h" // We need dirent struct

int main(int argc, char **argv)
{
    char *path = "/";
    if (argc > 1) {
        path = argv[1];
    }

    int fd = sys_open(path, 0);
    if (fd < 0) {
        sys_print("ls: cannot open directory\n");
        return 1;
    }

    struct dirent de;
    int index = 0;
    while (sys_readdir(fd, &de, index++) == 1) {
        sys_print(de.name);
        sys_print("  ");
    }
    sys_print("\n");

    sys_close(fd);
    return 0;
}
