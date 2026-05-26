#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

#ifndef NULL
#define NULL ((void*)0)
#endif

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        printf("Usage: grep <pattern> <filename>\n");
        return 1;
    }

    char *pattern = argv[1];
    char *filename = argv[2];

    int fd = sys_open(filename, 0);
    if (fd < 0)
    {
        printf("grep: could not open file: ");
        printf(filename);
        printf("\n");
        return 1;
    }

    char buffer[1024];
    int bytes_read = sys_read_vfs(fd, buffer, 1023);
    if (bytes_read <= 0)
    {
        sys_close(fd);
        return 0;
    }
    buffer[bytes_read] = '\0';

    char *line = buffer;
    char *next_line;
    while (line && *line != '\0')
    {
        next_line = strchr(line, '\n');
        if (next_line)
        {
            *next_line = '\0';
        }

        if (strstr(line, pattern))
        {
            printf(line);
            printf("\n");
        }

        if (next_line)
        {
            line = next_line + 1;
        }
        else
        {
            line = NULL;
        }
    }

    sys_close(fd);
    return 0;
}
