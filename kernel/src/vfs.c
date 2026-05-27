#include "vfs.h"
#include "util.h"
#include "kmalloc.h"
#include "stdio.h"
#include "task.h"

//.

fs_node_t *fs_root = 0;

static fs_node_t *root_nodes[16];
static int root_nodes_count = 0;

static struct dirent *root_readdir(fs_node_t *node, uint32_t index)
{
    (void)node;
    if (index < (uint32_t)root_nodes_count)
    {
        static struct dirent de;
        strcpy(de.name, root_nodes[index]->name);
        de.ino = index;
        return &de;
    }
    return NULL;
}

static fs_node_t *root_finddir(fs_node_t *node, char *name)
{
    (void)node;
    for (int i = 0; i < root_nodes_count; i++)
    {
        if (strcmp(name, root_nodes[i]->name) == 0)
        {
            return root_nodes[i];
        }
    }
    return NULL;
}

void vfs_init()
{
    fs_root = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(fs_root, 0, sizeof(fs_node_t));
    strcpy(fs_root->name, "/");
    fs_root->flags = VFS_DIRECTORY;
    fs_root->readdir = root_readdir;
    fs_root->finddir = root_finddir;
}

void vfs_mount(fs_node_t *node)
{
    if (root_nodes_count < 16)
    {
        root_nodes[root_nodes_count++] = node;
    }
}

uint32_t read_fs(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    if (node->read != 0)
        return node->read(node, offset, size, buffer);
    else
        return 0;
}

uint32_t write_fs(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    if (node->write != 0)
        return node->write(node, offset, size, buffer);
    else
        return 0;
}

void open_fs(fs_node_t *node, uint8_t read, uint8_t write)
{
    (void)read;
    (void)write;
    if (node->open != 0)
        node->open(node);
}

void close_fs(fs_node_t *node)
{
    if (node->close != 0)
        node->close(node);
}

struct dirent *readdir_fs(fs_node_t *node, uint32_t index)
{
    if ((node->flags & 0x07) == VFS_DIRECTORY && node->readdir != 0)
        return node->readdir(node, index);
    else
        return 0;
}

fs_node_t *finddir_fs(fs_node_t *node, char *name)
{
    if ((node->flags & 0x07) == VFS_DIRECTORY && node->finddir != 0)
        return node->finddir(node, name);
    else
        return 0;
}

fs_node_t *vfs_lookup(const char *path)
{
    if (!fs_root || !path)
        return NULL;
    if (path[0] != '/')
        return NULL;

    fs_node_t *current = fs_root;
    char buffer[256];
    uint32_t path_len = strlen(path);
    // printf("DEBUG: path = %s \n", path);
    if (path_len >= 256)
        return NULL;

    strcpy(buffer, path + 1);

    char *token = buffer;
    while (*token)
    {
        char *next = strchr(token, '/');
        if (next)
            *next = '\0';

        if (*token != '\0')
        {
            // printf("DEBUG: token= %s \n", token);

            fs_node_t *next_node = finddir_fs(current, token);
            if (!next_node)
                return NULL;

            /* IF this node is a mountpoint, switch root */
            if (next_node->flags & VFS_MOUNTPOINT && next_node->ptr)
            {
                next_node = next_node->ptr;
            }

            current = next_node;
        }

        if (!next)
            break;
        token = next + 1;
    }

    return current;
}

int vfs_open(const char *path, uint32_t flags)
{
    fs_node_t *node = vfs_lookup(path);
    if (!node)
        return -1;

    int fd = -1;
    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++)
    {
        if (currentTask->fd_table[i] == NULL)
        {
            fd = i;
            break;
        }
    }

    if (fd == -1)
        return -1;

    File *f = (File *)kmalloc(sizeof(File));
    memset(f, 0, sizeof(File));
    f->node = node;
    f->offset = 0;
    f->flags = flags;
    f->ref_count = 1;

    currentTask->fd_table[fd] = f;

    open_fs(node, 1, 1);
    return fd;
}

int vfs_close_for_task(struct Task *task, int fd)
{
    if (fd < 0 || fd >= MAX_FILES_PER_PROCESS || !task->fd_table[fd])
        return -1;

    File *f = task->fd_table[fd];
    task->fd_table[fd] = NULL; // Clear first to prevent concurrent access issues

    f->ref_count--;
    if (f->ref_count <= 0)
    {
        close_fs(f->node);
        kfree(f);
    }

    return 0;
}

int vfs_close(int fd)
{
    return vfs_close_for_task(currentTask, fd);
}

int vfs_read(int fd, uint8_t *buffer, uint32_t size)
{
    if (fd < 0 || fd >= MAX_FILES_PER_PROCESS || !currentTask->fd_table[fd])
        return -1;

    File *f = currentTask->fd_table[fd];
    uint32_t bytes_read = read_fs(f->node, f->offset, size, buffer);
    f->offset += bytes_read;
    return bytes_read;
}

int vfs_write(int fd, uint8_t *buffer, uint32_t size)
{
    if (fd < 0 || fd >= MAX_FILES_PER_PROCESS || !currentTask->fd_table[fd])
        return -1;

    File *f = currentTask->fd_table[fd];
    uint32_t bytes_written = write_fs(f->node, f->offset, size, buffer);
    f->offset += bytes_written;
    return bytes_written;
}