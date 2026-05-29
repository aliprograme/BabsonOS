// userland
#include "syscall.h"
#include "stdio.h"

int main(int argc, char **argv)
{
    if (argc < 4)
    {
        printf("Usage: mount <source> <target> <fstype>\n");
        return 1;
    }

    int r = sys_mount(
        argv[1],
        argv[2],
        argv[3]);

    if (r < 0)
    {
        printf("mount failed\n");
        return 1;
    }

    printf("mount success\n");

    return 0;
}