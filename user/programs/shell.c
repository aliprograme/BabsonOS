#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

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

    int len = strlen(buf);
    while (len > 0 && buf[len - 1] == ' ')
    {
        buf[len - 1] = 0;
        len--;
    }
}

int main()
{
    sys_print("BabsonOS Shell Loaded\n");
    sys_print("Type 'help' for commands\n");

    char buffer[256];

    while (1)
    {
        sys_print("> ");
        sys_read(buffer, 256);

        clean_input(buffer);

        if (buffer[0] == 0)
            continue;

        // ---------------- BASIC ----------------
        if (strcmp(buffer, "hello") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_print("Hello!\n");
        }
        else if (strcmp(buffer, "exit") == 0)
        {
            sys_exit();
        }
        else if (strcmp(buffer, "clear") == 0)
        {
            sys_clear();
        }
        else if (strncmp(buffer, "echo ", 5) == 0)
        {
            printf(buffer);
            printf("\n");
            printf(buffer + 5);
            printf("\n");
        }

        // ---------------- FILE SYSTEM ----------------
        else if (strcmp(buffer, "ls") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_ls("");
        }
        else if (strncmp(buffer, "ls ", 3) == 0)
        {
            printf(buffer);
            printf("\n");
            sys_ls(buffer + 3);
        }
        else if (strncmp(buffer, "cat ", 4) == 0)
        {
            printf(buffer);
            printf("\n");
            sys_cat(buffer + 4);
        }

        // ---------------- PROCESS ----------------
        else if (strcmp(buffer, "ps") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_ps();
        }
        else if (strncmp(buffer, "kill ", 5) == 0)
        {
            printf(buffer);
            printf("\n");
            sys_kill(atoi(buffer + 5));
        }
        else if (strncmp(buffer, "exec ", 5) == 0)
        {
            printf(buffer);
            printf("\n");
            sys_exec(buffer + 5);
        }
        else if (strcmp(buffer, "findpid") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_find_pid(0);
        }

        // ---------------- SYSTEM ----------------
        else if (strcmp(buffer, "uptime") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_uptime();
        }
        else if (strcmp(buffer, "reboot") == 0)
        {
            sys_reboot();
        }
        else if (strcmp(buffer, "free") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_free();
        }
        else if (strcmp(buffer, "heap") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_heap();
        }
        else if (strcmp(buffer, "help") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_help();
        }

        // ---------------- SCHEDULER ----------------
        else if (strcmp(buffer, "yield") == 0)
        {
            printf(buffer);
            printf("\n");
            sys_yield();
        }

        else
        {
            sys_print("Unknown command. Type 'help'\n");
        }
    }
}