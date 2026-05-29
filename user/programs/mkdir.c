#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

int main(int argc, char **argv)
{
    // If no argument is passed (e.g. just typed "mkdir")
    if (argc < 2)
    {
        printf("Usage: mkdir <directory_name>\n");
        sys_exit();
    }

    // Call the system call defined in user_syscall.h
    int result = sys_mkdir(argv[1]);

    if (result < 0)
    {
        printf("mkdir: cannot create directory");
        sys_exit();
    }

    sys_exit();
    return 0;
}