#include "syscall.h"
#include "stdio.h"

int main()
{
    printf("BabsonOS Userland Help\n");
    printf("----------------------\n");
    printf("help          - Show this help menu\n");
    printf("ls [path]     - List directory contents\n");
    printf("cat [file]    - Display file contents\n");
    printf("clear         - Clear screen\n");
    printf("ps            - List processes\n");
    printf("kill [pid]    - Terminate a process\n");
    printf("uptime        - System uptime and time\n");
    printf("free          - Memory usage\n");
    printf("reboot        - Restart the computer\n");
    printf("exit          - Exit current shell\n");
    printf("\n");
    printf("Advanced features:\n");
    printf("[cmd1] | [cmd2] - Pipe output of cmd1 to cmd2\n");
    printf("[cmd] > [file]  - Redirect output to file (in /tmp/)\n");
    printf("\n");
    return 0;
}
