#include "vga.h"
#include "stdio.h"
#include "input.h"
#include "kmalloc.h"
#include "util.h"
#include "tarfs.h"

#define MAX_ARGS 8

// Simple string comparison
int strcmp(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (*a != *b)
            return 1;
        a++;
        b++;
    }
    return (*a == *b) ? 0 : 1;
}

// Convert a numeric string (e.g., "1024" or "0xC0401000") into an unsigned integer
uint32_t atoi_or_hex(const char *str)
{
    uint32_t res = 0;
    int i = 0;

    // Check for hex prefix (0x)
    if (str[0] == '0' && (str[1] == 'x' || str[1] == 'X'))
    {
        i = 2;
        while (str[i] != '\0')
        {
            char c = str[i];
            res <<= 4;
            if (c >= '0' && c <= '9')
                res += (c - '0');
            else if (c >= 'a' && c <= 'f')
                res += (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                res += (c - 'A' + 10);
            else
                return 0; // Malformed hex
            i++;
        }
        return res;
    }

    // Fallback to standard base-10 decimal
    while (str[i] != '\0')
    {
        if (str[i] < '0' || str[i] > '9')
            return 0; // Malformed integer
        res = res * 10 + (str[i] - '0');
        i++;
    }
    return res;
}

// Splits an input string into an array of arguments by modifying spaces to '\0'
int tokenize(char *line, char *args[])
{
    int argc = 0;
    bool in_token = false;

    for (int i = 0; line[i] != '\0'; i++)
    {
        if (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')
        {
            line[i] = '\0'; // Seal off the token string
            in_token = false;
        }
        else
        {
            if (!in_token)
            {
                if (argc < MAX_ARGS)
                {
                    args[argc++] = &line[i];
                }
                in_token = true;
            }
        }
    }
    return argc;
}

void process_command(char *cmd)
{
    // Shift display downward before executing anything
    putc('\n');

    char *args[MAX_ARGS];
    int argc = tokenize(cmd, args);

    // Guard against empty commands (e.g. user hitting Enter repeatedly)
    if (argc == 0)
    {
        return;
    }

    if (strcmp(args[0], "help") == 0)
    {
        printf("Available commands:\n");
        printf("  help                    - Display this menu\n");
        printf("  clear                   - Clear the terminal screen\n");
        printf("  heap                    - Print live heap allocation maps\n");
        printf("  ls                      - List files inside the ramdisk\n");
        printf("  cat <filename>          - Read text contents of a file\n");
        printf("  malloc <bytes>          - Allocate bytes dynamically from heap\n");
        printf("  free <0xAddress>        - Pass pointer address back to allocator\n");
    }
    else if (strcmp(args[0], "ls") == 0)
    {
        printf("Contents of Initial Ramdisk:\n");
        tarfs_list_files();
    }
    else if (strcmp(args[0], "cat") == 0)
    {
        if (argc < 2)
        {
            printf("Usage: cat <filename>\nExample: cat readme.txt\n");
            return;
        }

        uint32_t size = 0;
        char *file_data = tarfs_cat(args[1], &size);

        if (file_data == NULL)
        {
            printf("File not found: %s\n", args[1]);
        }
        else
        {
            // Print the characters file byte-by-byte
            for (uint32_t i = 0; i < size; i++)
            {
                putc(file_data[i]);
            }
            printf("\n"); // End with clean line
        }
    }
    else if (strcmp(args[0], "clear") == 0)
    {
        Reset();
    }
    else if (strcmp(args[0], "heap") == 0)
    {
        printf("--- HEAP ALLOCATOR METRICS ---\n");
        kmalloc_debug_dump();
    }
    else if (strcmp(args[0], "malloc") == 0)
    {
        if (argc < 2)
        {
            printf("Usage: malloc <bytes>\nExample: malloc 128\n");
            return;
        }

        uint32_t size = atoi_or_hex(args[1]);
        if (size == 0)
        {
            printf("Error: Size must be a valid number greater than zero.\n");
            return;
        }

        void *ptr = kmalloc(size);
        if (ptr == NULL)
        {
            printf("Allocation Failed: Out of Memory or Heap Exhaustion.\n");
        }
        else
        {
            printf("Allocated %d bytes successfully.\n", size);
            printf("User Address: 0x%x\n", (uint32_t)ptr);
        }
    }
    else if (strcmp(args[0], "free") == 0)
    {
        if (argc < 2)
        {
            printf("Usage: free <0xAddress>\nExample: free 0xC0400010\n");
            return;
        }

        uint32_t addr = atoi_or_hex(args[1]);
        if (addr == 0)
        {
            printf("Error: Please provide a valid hex target address.\n");
            return;
        }

        printf("Attempting to free address space at 0x%x...\n", addr);
        kfree((void *)addr);
        printf("Done.\n");
    }
    else
    {
        printf("Unknown command: %s\n", args[0]);
    }
}