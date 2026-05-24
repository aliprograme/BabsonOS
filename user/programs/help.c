#include "syscall.h"

int main()
{
    sys_print("BabsonOS Userland Help\n");
    sys_print("----------------------\n");
    sys_print("help          - Show this help menu\n");
    sys_print("ls [path]     - List directory contents\n");
    sys_print("cat [file]    - Display file contents\n");
    sys_print("echo [text]   - Print text to screen\n");
    sys_print("clear         - Clear screen\n");
    sys_print("ps            - List processes\n");
    sys_print("kill [pid]    - Terminate a process\n");
    sys_print("uptime        - System uptime and time\n");
    sys_print("free          - Memory usage\n");
    sys_print("reboot        - Restart the computer\n");
    sys_print("exit          - Exit current shell\n");
    sys_print("\n");
    sys_print("Advanced features:\n");
    sys_print("[cmd1] | [cmd2] - Pipe output of cmd1 to cmd2\n");
    sys_print("[cmd] > [file]  - Redirect output to file (in /tmp/)\n");
    sys_print("\n");
    return 0;
}
