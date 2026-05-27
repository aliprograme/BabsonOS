#include "syscall.h"
#include "stdio.h"
#include "string.h"

void print_hex(unsigned char x)
{
    char hex[] = "0123456789ABCDEF";

    char out[3];
    out[0] = hex[(x >> 4) & 0xF];
    out[1] = hex[x & 0xF];
    out[2] = 0;

    sys_write(1, out, 2);
}

int main()
{
    int fd = sys_open("/dev/hda", 0);

    if (fd < 0)
    {
        sys_write(1, "FAILED to open /dev/hda\n", 25);
        return 1;
    }

    sys_write(1, "Opened /dev/hda\n", 17);

    unsigned char buffer[512 * 4];

    sys_read(fd, buffer, 512 * 4);

    for (int s = 0; s < 4; s++)
    {
        sys_write(1, "Sector: ", 8);

        for (int i = 0; i < 20; i++)
        {
            print_hex(buffer[s * 512 + i]);
            sys_write(1, " ", 1);
        }

        sys_write(1, "\n", 1);
    }

    sys_write(1, "\n", 1);

    sys_close(fd);

    return 0;
}