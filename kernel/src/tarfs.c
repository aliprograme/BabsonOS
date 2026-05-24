#include "tarfs.h"
#include "memory.h"
#include "stdio.h"
#include "kmalloc.h"
#include "util.h"

static uint32_t tarfs_virtual_start = 0xE0000000;
static uint32_t tarfs_size = 0;

static uint32_t tar_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);
static void tar_close(fs_node_t *node);
static struct dirent *tar_readdir(fs_node_t *node, uint32_t index);
static fs_node_t *tar_finddir(fs_node_t *node, char *name);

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
        uint32_t mode = octal_to_int(header->mode, 8);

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

// Helper to match names while ignoring the optional "./" prefix
static int tar_match_name(const char *tar_name, const char *search_name)
{
    if (tar_name[0] == '.' && tar_name[1] == '/')
    {
        tar_name += 2;
    }
    return strcmp(tar_name, search_name) == 0;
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

        if (tar_match_name(header->name, filename))
        {
            *out_size = file_size;
            // The file content lives exactly 512 bytes after the header start
            return (char *)(address + 512);
        }

        address += 512 + ((file_size + 511) & ~511);
    }

    return NULL; // File not found
}

// --- VFS IMPLEMENTATION ---

static fs_node_t *tar_root;
static struct dirent dirent_struct;

fs_node_t *init_tarfs_vfs(void)
{
    if (!tar_root)
    {
        tar_root = (fs_node_t *)kmalloc(sizeof(fs_node_t));
        memset(tar_root, 0, sizeof(fs_node_t));

        strcpy(tar_root->name, "tarfs");
        tar_root->mask = tar_root->uid = tar_root->gid = 0;
        tar_root->length = 0;

        tar_root->flags = VFS_DIRECTORY;

        tar_root->read = NULL;
        tar_root->write = NULL;
        tar_root->open = NULL;
        tar_root->close = tar_close;

        tar_root->readdir = tar_readdir;
        tar_root->finddir = tar_finddir;
    }

    return tar_root;
}

static uint32_t tar_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    uint32_t file_size = 0;
    char *data = tarfs_cat(node->name, &file_size);
    if (!data)
        return 0;

    if (offset >= file_size)
        return 0;
    if (offset + size > file_size)
        size = file_size - offset;

    memcpy(buffer, (uint8_t *)(data + offset), size);
    return size;
}

static void tar_close(fs_node_t *node)
{
    // Only free the node if it's NOT the root node
    if (node != tar_root)
    {
        kfree(node);
    }
}

static struct dirent *tar_readdir(fs_node_t *node, uint32_t index)
{
    (void)node;
    uint32_t address = tarfs_virtual_start;
    uint32_t i = 0;

    while (address < tarfs_virtual_start + tarfs_size)
    {
        TarHeader *header = (TarHeader *)address;
        if (header->name[0] == '\0')
            break;

        if (i == index)
        {
            const char *name = header->name;
            if (name[0] == '.' && name[1] == '/')
                name += 2;
            strcpy(dirent_struct.name, (char *)name);
            dirent_struct.ino = i;
            return &dirent_struct;
        }

        uint32_t file_size = octal_to_int(header->size, 12);
        address += 512 + ((file_size + 511) & ~511);
        i++;
    }
    return NULL;
}

static fs_node_t *tar_finddir(fs_node_t *node, char *name)
{
    (void)node;
    uint32_t address = tarfs_virtual_start;
    while (address < tarfs_virtual_start + tarfs_size)
    {
        TarHeader *header = (TarHeader *)address;
        if (header->name[0] == '\0')
            break;

        if (tar_match_name(header->name, name))
        {

            fs_node_t *file = (fs_node_t *)kmalloc(sizeof(fs_node_t));
            memset(file, 0, sizeof(fs_node_t));

            const char *hname = header->name;
            if (hname[0] == '.' && hname[1] == '/')
                hname += 2;
            strcpy(file->name, (char *)hname);

            file->mask = file->uid = file->gid = 0;
            file->length = octal_to_int(header->size, 12);
            file->inode = 0;
            file->flags = (header->typeflag == '5') ? VFS_DIRECTORY : VFS_FILE;
            file->read = tar_read;
            file->close = tar_close;
            file->readdir = tar_readdir;
            file->finddir = tar_finddir;
            return file;
        }

        uint32_t file_size = octal_to_int(header->size, 12);
        address += 512 + ((file_size + 511) & ~511);
    }
}