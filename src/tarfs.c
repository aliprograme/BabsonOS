#include "tarfs.h"
#include "memory.h"
#include "stdio.h"
#include "kmalloc.h"
#include "util.h"

static uint32_t tarfs_virtual_start = 0xE0000000;
static uint32_t tarfs_size = 0;

// Helper: Convert ASCII Octal string to a normal integer
static uint32_t octal_to_int(const char *str, int size)
{
    uint32_t result = 0;
    for (int i = 0; i < size && str[i] != '\0' && str[i] != ' '; i++)
    {
        result = result * 8 + (str[i] - '0');
    }
    return result;
}

static void print_permissions(uint32_t mode)
{
    char perms[10];

    perms[0] = (mode & 0400) ? 'r' : '-';
    perms[1] = (mode & 0200) ? 'w' : '-';
    perms[2] = (mode & 0100) ? 'x' : '-';

    perms[3] = (mode & 0040) ? 'r' : '-';
    perms[4] = (mode & 0020) ? 'w' : '-';
    perms[5] = (mode & 0010) ? 'x' : '-';

    perms[6] = (mode & 0004) ? 'r' : '-';
    perms[7] = (mode & 0002) ? 'w' : '-';
    perms[8] = (mode & 0001) ? 'x' : '-';

    perms[9] = '\0';

    printf("%s", perms);
}

// Simple string comparison helper
static int mystrcmp(const char *a, const char *b)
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

void initTarfs(uint32_t physical_start, uint32_t physical_end)
{
    tarfs_size = physical_end - physical_start;
    uint32_t page_count = (tarfs_size + 4095) / 4096;

    // Map the ramdisk's physical frames into dedicated virtual address space.
    for (uint32_t i = 0; i < page_count; i++)
    {
        uint32_t phys = physical_start + (i * 0x1000);
        uint32_t virt = tarfs_virtual_start + (i * 0x1000);
        memMapPage(virt, phys, 0); // Read-only is fine for a ramdisk!
    }

    printf("[TARFS]: Ramdisk mapped successfully (%d KB)\n", tarfs_size / 1024);
}

// List all files inside the loaded .tar archive (The 'ls' command backend)
// List all files inside the loaded .tar archive (The 'ls' command backend)
void tarfs_list_files(void)
{
    uint32_t address = tarfs_virtual_start;
    uint32_t end_address = tarfs_virtual_start + tarfs_size;

    printf("TYPE PERMISSIONS  USER:GROUP   SIZE        NAME\n");
    printf("--------------------------------------------------------\n");

    while (address < end_address)
    {
        TarHeader *header = (TarHeader *)address;

        // End of archive
        if (header->name[0] == '\0')
        {
            break;
        }

        uint32_t file_size = octal_to_int(header->size, 12);
        uint32_t mode      = octal_to_int(header->mode, 8);

        char type = '?';

        switch (header->typeflag)
        {
            case '0':
            case '\0':
                type = '-'; // regular file
                break;

            case '5':
                type = 'd'; // directory
                break;

            case '2':
                type = 'l'; // symlink
                break;

            default:
                type = '?';
                break;
        }

        // TYPE
        printf("%c", type);

        // PERMISSIONS
        print_permissions(mode);

        // USER / GROUP
        printf("     ");

        if (header->uname[0] != '\0')
        {
            printf("%s", header->uname);
        }
        else
        {
            printf("root");
        }

        printf(":");

        if (header->gname[0] != '\0')
        {
            printf("%s", header->gname);
        }
        else
        {
            printf("root");
        }

        // SIZE
        printf("     ");

        if (file_size < 1024)
        {
            printf("%d B", file_size);
        }
        else if (file_size < (1024 * 1024))
        {
            printf("%d KB", file_size / 1024);
        }
        else
        {
            printf("%d MB", file_size / (1024 * 1024));
        }

        // ALIGNMENT SPACING
        if (file_size < 10)
            printf("          ");
        else if (file_size < 100)
            printf("         ");
        else if (file_size < 1000)
            printf("        ");
        else if (file_size < 10000)
            printf("       ");
        else
            printf("      ");

        // NAME
        printf("%s", header->name);

        // Add slash to directories
        if (type == 'd')
        {
            printf("/");
        }

        // Symlink target
        if (type == 'l' && header->linkname[0] != '\0')
        {
            printf(" -> %s", header->linkname);
        }

        printf("\n");

        // Advance to next TAR entry
        address += 512 + ((file_size + 511) & ~511);
    }

    printf("--------------------------------------------------------\n");
}

// Look up a specific file and return a direct pointer to its contents
char *tarfs_cat(const char *filename, uint32_t *out_size)
{
    uint32_t address = tarfs_virtual_start;
    uint32_t end_address = tarfs_virtual_start + tarfs_size;

    while (address < end_address)
    {
        TarHeader *header = (TarHeader *)address;

        if (header->name[0] == '\0')
        {
            break;
        }

        uint32_t file_size = octal_to_int(header->size, 12);

        if (mystrcmp(header->name, filename) == 0)
        {
            *out_size = file_size;
            // The file content lives exactly 512 bytes after the header start
            return (char *)(address + 512);
        }

        address += 512 + ((file_size + 511) & ~511);
    }

    return NULL; // File not found
}