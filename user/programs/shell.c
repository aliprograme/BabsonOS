#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

static void clean_input(char *buf)
{
    if (!buf) return;

    // remove newline
    for (int i = 0; buf[i]; i++)
    {
        if (buf[i] == '\n' || buf[i] == '\r')
        {
            buf[i] = 0;
            break;
        }
    }

    // trim trailing spaces
    int len = strlen(buf);
    while (len > 0 && buf[len - 1] == ' ')
    {
        buf[len - 1] = 0;
        len--;
    }
}

static int execute_command(char *cmdline, int in_fd, int out_fd)
{
    printf(cmdline);
    printf("\n");
    int pid = sys_fork();
    if (pid == 0)
    {
        // Child
        if (in_fd != 0)
        {
            sys_dup2(in_fd, 0);
            sys_close(in_fd);
        }
        if (out_fd != 1)
        {
            sys_dup2(out_fd, 1);
            sys_close(out_fd);
        }

        // Close all other FDs to be safe
        for (int i = 3; i < 32; i++)
            sys_close(i);

        char full_cmd[256];
        char temp[256];

        strcpy(temp, cmdline);

        /* Split command and arguments */
        char *args = strchr(temp, ' '); // we find the address of the space that seprate command eg "ls /tarfs"

        if (args)
        {
            *args = '\0'; //now we replace space with null terminator so it seperate the cmd now "["ls","tarfs"]"
            args++; //args point to /tarfs
        }

        /* temp now contains command only */

        if (temp[0] == '/')
        {
            strcpy(full_cmd, temp);
        }
        else
        {
            strcpy(full_cmd, "/tarfs/");
            strcat(full_cmd, temp);
        }

        /* Reattach arguments */
        if (args)
        {
            strcat(full_cmd, " ");
            strcat(full_cmd, args);
        }

        sys_exec(full_cmd);
        sys_print("Command not found\n");
        sys_exit();
    }
    return pid;
}

static void run_pipeline(char *buffer)
{
    char *cmds[16]; // to store command tokens like ["ls","/tarfs"]
    int cmd_count = 0; //count command 2

    char *token = buffer; //pointer to buffer 
    while (*token)
    {
        while (*token == ' ') //we skip spaces 
            token++;
        if (*token == '\0') //check if its the end of token 
            break;
        cmds[cmd_count++] = token; // this store the address of the first letter in the command like for ls /tarfs -----> is stores the address of the "l" 
        char *pipe = strchr(token, '|'); //we look for the index if |
        if (!pipe) //if its just a single command like "ls /tarfs" 
            break;
        *pipe = '\0'; //else we replace the pipe | with a null terminator
        token = pipe + 1; //we move to the command after the pipe eg "ls | grep" now the token point to "g"
    }

    int last_in = 0; //
    int pids[16]; // to store the pid of the amount of command we run using the pipe eg for "ls | grep" well have 2 pid cause "ls" is a process with pid and "grep" is another process

    for (int i = 0; i < cmd_count; i++)
    {
        int pipefd[2] = {-1, -1};
        int out_fd = 1;

        if (i < cmd_count - 1)
        {
            if (sys_pipe(pipefd) < 0)
            {
                sys_print("Pipe failed\n");
                return;
            }
            out_fd = pipefd[1];
        }

        // Handle redirection for the last command in pipeline
        if (i == cmd_count - 1)
        {
            char *redir = strchr(cmds[i], '>');
            if (redir)
            {
                *redir = '\0';
                char *file_raw = redir + 1;
                while (*file_raw == ' ')
                    file_raw++;
                clean_input(file_raw);

                // Ensure the path has a leading slash for the VFS
                char file[256];
                if (file_raw[0] != '/')
                {
                    strcpy(file, "/");
                    strcat(file, file_raw);
                }
                else
                {
                    strcpy(file, file_raw);
                }

                // 1. Try to open it assuming it already exists
                out_fd = sys_open(file, 0); 
                
                // 2. If it returns -1, it doesn't exist! Let's create it safely.
                if (out_fd < 0)
                {
                    sys_touch(file);            // Create the file node dynamically via VFS
                    out_fd = sys_open(file, 0); // Open it now that it exists
                }

                // 3. If it STILL fails to open, we catch the system error
                if (out_fd < 0)
                {
                    sys_print("Failed to open redirection file\n");
                    return;
                }
            }
        }

        clean_input(cmds[i]);
        pids[i] = execute_command(cmds[i], last_in, out_fd);

        // Parent cleanup
        if (last_in != 0)
            sys_close(last_in);
        if (out_fd != 1)
            sys_close(out_fd);

        if (i < cmd_count - 1)
        {
            last_in = pipefd[0];
        }
    }

    for (int i = 0; i < cmd_count; i++)
    {
        if (pids[i] > 0)
            sys_wait(pids[i]);
    }
}

static void draw_welcome()
{
    sys_clear();
    
    // 1. Digital Grid Background (Faint green)
    for (int i = 0; i < 800; i += 50)
        sys_gfx_line(i, 0, i, 600, 0xFF002200);
    for (int i = 0; i < 600; i += 50)
        sys_gfx_line(0, i, 800, i, 0xFF002200);

    // 2. Main Terminal Frame
    sys_gfx_rect(50, 50, 700, 500, 0xFF00FF00, 0); // Outer green
    sys_gfx_rect(55, 55, 690, 490, 0xFF005500, 0); // Inner darker green

    // 3. Central "Access" Circle
    sys_gfx_circle(400, 300, 120, 0xFF00AA00, 0);
    sys_gfx_circle(400, 300, 125, 0xFF00FF00, 0);
    
    // 4. "Scanning" Line Animation
    for (int i = 0; i < 40; i++) {
        int y = 100 + (i * 10);
        sys_gfx_line(60, y, 740, y, 0xFF00FF00);
        for (volatile int delay = 0; delay < 2000000; delay++); // Minimal delay
        sys_gfx_line(60, y, 740, y, 0xFF001100); // Leave a trail
    }

    // 5. Text Overlay
    sys_print("\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n");
    sys_print("                [ SYSTEM ACCESS GRANTED ]\n");
    sys_print("                -------------------------\n");
    sys_print("                WELCOME TO BABSON OS v2.1\n");
    sys_print("                KERNEL: STABLE  MOD: GFX \n");
    sys_print("\n                Press ENTER to Initialize...");
    
    char c;
    sys_read(0, &c, 1);
    sys_clear();
}

int main()
{
    // Initialize standard file descriptors if they don't exist.
    // This ensures the shell itself doesn't use FDs 0, 1 for pipes
    int dev_vga = sys_open("/dev/console", 0);
    if (dev_vga != -1)
    {
        if (dev_vga != 0)
        {
            sys_dup2(dev_vga, 0); 
            sys_dup2(dev_vga, 1);
            sys_dup2(dev_vga, 2);
            sys_close(dev_vga);
        }
        else
        {
            // Already 0
            sys_dup2(0, 1);
            sys_dup2(0, 2);
        }
    }

    draw_welcome();

    sys_print("BabsonOS Shell v2.1 (Stabilized)\n");
    sys_print("Type 'help' for commands\n");

    char buffer[256];

    while (1)
    {
        sys_print("> ");
        memset(buffer, 0, sizeof(buffer));  // 🔥 IMPORTANT FIX
        sys_read(0, buffer, 256);
        buffer[255] = '\0'; // safety

        clean_input(buffer);

        if (buffer[0] == 0)
            continue;

        if (strcmp(buffer, "exit") == 0)
        {
            sys_exit();
        }
        else if (strcmp(buffer, "clear") == 0)
        {
            sys_clear();
        }
        else if (strcmp(buffer, "reboot") == 0)
        {
            sys_reboot();
        }
        else if (strcmp(buffer, "ps") == 0)
        {
            sys_ps();
        }
        else if (strcmp(buffer, "uptime") == 0)
        {
            sys_uptime();
        }
        else if (strcmp(buffer, "free") == 0)
        {
            sys_free();
        }
        else if (strcmp(buffer, "heap") == 0)
        {
            sys_heap();
        }
        else
        {
            run_pipeline(buffer);
        }
    }
    return 0;
}
