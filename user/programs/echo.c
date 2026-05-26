#include "syscall.h"
#include "stdlib.h"
#include "string.h"

int main(int argc, char **argv)
{
    // We start at i = 1 to skip the program name (argv[0], which is usually "/tarfs/echo")
    for (int i = 1; i < argc; i++)
    {
        // Print the current argument string
        sys_write(1, argv[i], strlen(argv[i]));
        
        // If this isn't the last argument, print a spacing character between words
        if (i < argc - 1)
        {
            sys_write(1, " ", 1);
        }
    }
    
    // Print a trailing newline at the end of the line
    sys_write(1, "\n", 1);
    
    return 0;
}