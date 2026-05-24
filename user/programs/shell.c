#include "syscall.h"
#include "stdio.h"
#include "string.h"

static void clean_input(char *buf)
{
    for (int i = 0; buf[i] != 0; i++)
    {
        if (buf[i] == '\n' || buf[i] == '\r')
        {
            buf[i] = 0;
            break;
        }
    }

    // remove trailing spaces (VERY IMPORTANT)
    int len = strlen(buf);
    while (len > 0 && buf[len - 1] == ' ')
    {
        buf[len - 1] = 0;
        len--;
    }
}

int main()
{
    sys_print("BabsonOS Shell\n");

    char buffer[256];

    while (1)
    {
        sys_print("> ");

        sys_read(buffer, 256);

        clean_input(buffer);

        if (buffer[0] == 0)
            continue;

        if (strcmp(buffer, "hello") == 0)
        {
            sys_print("Hello!\n");
        }
        else if (strcmp(buffer, "exit") == 0)
        {
            sys_exit();
        }
        else
        {
            sys_print("Unknown command\n");
        }
    }
}