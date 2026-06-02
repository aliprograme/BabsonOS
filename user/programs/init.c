#include "syscall.h"
#include "stdio.h"

int main()
{
    sys_print("[INIT] started\n");

    int pid = sys_exec("/tarfs/help");

    while (1)
    {
        if (sys_find_pid(pid) == 0)
        {
            sys_print("[INIT] help died, restarting....\n");
            pid = sys_exec("/tarfs/help");
        }

        sys_yield();
    }

    return 0;
}