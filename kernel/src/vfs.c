#include "vfs.h"
#include "util.h"
#include "kmalloc.h"
#include "stdio.h"
#include "task.h"

fs_node_t *fs_root = 0;

typedef struct {
    char path[256];
    fs_node_t *node;
} vfs_mount_point_t;

static vfs_mount_point_t mount_registry[16];
static int mount_count = 0;

static fs_node_t *check_mount_registry(const char *path) {
    for (int i = 0; i < mount_count; i++) {
        if (strcmp(mount_registry[i].path, path) == 0) {
            return mount_registry[i].node;
        }
    }
    return NULL;
}

// Internal structure to track directory items without bloating fs_node_t
typedef struct {
    fs_node_t *children[128];
    int child_count;
} vfs_directory_t;

// New structure to track raw file data blocks in memory for root-level files
typedef struct {
    uint8_t data[4096]; // 4KB local memory storage buffer per file
    uint32_t size;      // Actual byte count written to the file
} vfs_file_t;

// Forward declaration to fix compiler ordering
static int root_touch(fs_node_t *node, const char *name, uint32_t mode);
/* ---------------- DIRECTORY WRAPPERS ---------------- */

static struct dirent *root_readdir(fs_node_t *node, uint32_t index)
{
    vfs_directory_t *dir = (vfs_directory_t *)node->ptr;
    if (!dir) return NULL;

    if (index < (uint32_t)dir->child_count)
    {
        static struct dirent de;
        strcpy(de.name, dir->children[index]->name);
        de.ino = index;
        return &de;
    }
    return NULL;
}

static fs_node_t *root_finddir(fs_node_t *node, char *name)
{
    vfs_directory_t *dir = (vfs_directory_t *)node->ptr;
    if (!dir) return NULL;

    for (int i = 0; i < dir->child_count; i++)
    {
        if (strcmp(name, dir->children[i]->name) == 0)
        {
            return dir->children[i];
        }
    }
    return NULL;
}

/* ---------------- NEW REGULAR FILE CALLBACKS ---------------- */

static void root_open(fs_node_t *node)
{
    // Optional: Log operations or track task reference opens if needed
    (void)node;
}

static void root_close(fs_node_t *node)
{
    (void)node;
}

static uint32_t root_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    vfs_file_t *file = (vfs_file_t *)node->ptr;
    if (!file || !buffer) return 0;

    // Bounds checking
    if (offset >= file->size) return 0;
    if (offset + size > file->size) {
        size = file->size - offset;
    }

    memcpy(buffer, file->data + offset, size);
    return size;
}

static uint32_t root_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer)
{
    vfs_file_t *file = (vfs_file_t *)node->ptr;
    if (!file || !buffer) return 0;

    // If writing from the absolute beginning, reset the size tracking for a fresh overwrite
    if (offset == 0) {
        file->size = 0;
        node->length = 0;
    }

    if (offset + size > 4096) {
        if (offset >= 4096) return 0;
        size = 4096 - offset; 
    }

    memcpy(file->data + offset, buffer, size);
    
    if (offset + size > file->size) {
        file->size = offset + size;
        node->length = file->size;
    }

    return size;
}
/* ---------------- FS MODIFICATION INTERFACES ---------------- */

static int root_mkdir(fs_node_t *node, const char *name, uint32_t mode)
{
    (void)mode;
    vfs_directory_t *parent_dir = (vfs_directory_t *)node->ptr;
    if (!parent_dir) return -1;

    if (parent_dir->child_count >= 128)
    {
        printf("[VFS]: Cannot create directory. Maximum folder child capacity reached.\n");
        return -1;
    }

    fs_node_t *new_node = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    if (!new_node) return -1;
    memset(new_node, 0, sizeof(fs_node_t));

    vfs_directory_t *new_dir_data = (vfs_directory_t *)kmalloc(sizeof(vfs_directory_t));
    if (!new_dir_data) {
        kfree(new_node);
        return -1;
    }
    memset(new_dir_data, 0, sizeof(vfs_directory_t));

    strcpy(new_node->name, name);
    new_node->flags   = VFS_DIRECTORY;
    new_node->readdir = root_readdir;
    new_node->finddir = root_finddir;
    new_node->mkdir   = root_mkdir;
    new_node->touch   = root_touch; // Allow touch inside subdirectories!
    new_node->ptr     = (void *)new_dir_data; 

    parent_dir->children[parent_dir->child_count++] = new_node;
    return 0;
}

static int root_touch(fs_node_t *node, const char *name, uint32_t mode)
{
    (void)mode;
    vfs_directory_t *parent_dir = (vfs_directory_t *)node->ptr;
    if (!parent_dir) return -1;

    if (parent_dir->child_count >= 128)
    {
        printf("[VFS]: Cannot create file. Maximum folder child capacity reached.\n");
        return -1;
    }

    // 1. Allocate a standard node for the new file descriptor boundary
    fs_node_t *new_file_node = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    if (!new_file_node) return -1;
    memset(new_file_node, 0, sizeof(fs_node_t));

    // 2. Allocate the internal dynamic file storage block
    vfs_file_t *new_file_data = (vfs_file_t *)kmalloc(sizeof(vfs_file_t));
    if (!new_file_data) {
        kfree(new_file_node);
        return -1;
    }
    memset(new_file_data, 0, sizeof(vfs_file_t));

    // 3. Configure file-specific hooks (No readdir/mkdir/touch for plain files)
    strcpy(new_file_node->name, name);
    new_file_node->flags   = VFS_FILE;
    new_file_node->length  = 0;
    new_file_node->open    = root_open;
    new_file_node->close   = root_close;
    new_file_node->read    = root_read;
    new_file_node->write   = root_write;
    new_file_node->ptr     = (void *)new_file_data; // Bind back pure file structure data

    // 4. Register within the parent directory structure slots
    parent_dir->children[parent_dir->child_count++] = new_file_node;
    return 0;
}

int vfs_mkdir(const char *path)
{
    if (!path || path[0] == '\0')
        return -1;

    char absolute_path[256];
    if (path[0] != '/')
    {
        if (1 + strlen(path) + 1 > 256) return -1;
        strcpy(absolute_path, "/");
        strcat(absolute_path, path);
    }
    else
    {
        if (strlen(path) + 1 > 256) return -1;
        strcpy(absolute_path, path);
    }

    char parent_path[256];
    char child_name[128];

    // Use strrchr to accurately find the final component slash!
    char *last_slash = strrchr(absolute_path, '/');
    if (!last_slash) return -1;

    if (last_slash == absolute_path)
    {
        strcpy(parent_path, "/");
        strcpy(child_name, last_slash + 1);
    }
    else
    {
        int parent_len = last_slash - absolute_path;
        strncpy(parent_path, absolute_path, parent_len);
        parent_path[parent_len] = '\0';
        strcpy(child_name, last_slash + 1);
    }

    fs_node_t *parent_node = vfs_lookup(parent_path);
    if (!parent_node)
    {
        printf("[VFS]: Parent directory '%s' not found.\n", parent_path);
        return -1;
    }

    // Check if it already exists
    if (finddir_fs(parent_node, child_name) != NULL)
    {
        return 0; // Success (already exists)
    }

    if ((parent_node->flags & 0x07) == VFS_DIRECTORY && parent_node->mkdir != 0)
    {
        return parent_node->mkdir(parent_node, child_name, 0777);
    }
    else
    {
        printf("[VFS]: Parent does not support directory creation.\n");
        return -1;
    }
}

int vfs_touch(const char *path){
    if (!path || path[0] == '\0')
        return -1;

    char absolute_path[256];
    if (path[0] != '/')
    {
        if (1 + strlen(path) + 1 > 256) return -1;
        strcpy(absolute_path, "/");
        strcat(absolute_path, path);
    }
    else
    {
        if (strlen(path) + 1 > 256) return -1;
        strcpy(absolute_path, path);
    }

    char parent_path[256];
    char file_name[128];

    // Use strrchr to accurately find the final component slash!
    char *last_slash = strrchr(absolute_path, '/');
    if (!last_slash) return -1;

    if (last_slash == absolute_path)
    {
        strcpy(parent_path, "/");
        strcpy(file_name, last_slash + 1);
    }
    else
    {
        int parent_len = last_slash - absolute_path;
        strncpy(parent_path, absolute_path, parent_len);
        parent_path[parent_len] = '\0';
        strcpy(file_name, last_slash + 1);
    }

    fs_node_t *parent_node = vfs_lookup(parent_path);
    if (!parent_node)
    {
        printf("[VFS]: Parent directory '%s' not found.\n", parent_path);
        return -1;
    }

    // Check if it already exists
    if (finddir_fs(parent_node, file_name) != NULL)
    {
        return 0; // Success (already exists)
    }

    if ((parent_node->flags & 0x07) == VFS_DIRECTORY && parent_node->touch != 0)
    {
        return parent_node->touch(parent_node, file_name, 0777);
    }
    else
    {
        printf("[VFS]: Parent does not support file creation.\n");
        return -1;
    }

}

void vfs_init()
{
    // Create the base root node
    fs_root = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(fs_root, 0, sizeof(fs_node_t));
    strcpy(fs_root->name, "/");
    fs_root->flags = VFS_DIRECTORY;
    fs_root->readdir = root_readdir;
    fs_root->finddir = root_finddir;
    fs_root->mkdir = root_mkdir;
    fs_root->touch = root_touch;

    // Allocate the dynamic child tracking storage for root
    vfs_directory_t *root_dir = (vfs_directory_t *)kmalloc(sizeof(vfs_directory_t));
    memset(root_dir, 0, sizeof(vfs_directory_t));
    fs_root->ptr = (void *)root_dir;
}

// 🔥 UPDATED: Dynamic mount point finder
int vfs_mount_to(const char *target_path, fs_node_t *fs_root_node)
{
    if (!target_path || !fs_root_node) return -1;

    // 1. Look up the normal directory you created (e.g., "/aliyu")
    fs_node_t *target_node = vfs_lookup(target_path);
    if (!target_node)
    {
        printf("[VFS]: Mount target '%s' not found. Create it first!\n", target_path);
        return -1;
    }

    // 2. Double-check it's a directory
    if ((target_node->flags & 0x07) != VFS_DIRECTORY)
    {
        printf("[VFS]: Mount target '%s' is not a directory.\n", target_path);
        return -1;
    }

    // 3. Mark it as a mount point and link the EXT2 root node to it
    target_node->flags |= VFS_MOUNTPOINT;
    target_node->mount  = fs_root_node;
    
    // 4. Register in persistent registry
    if (mount_count < 16) {
        strcpy(mount_registry[mount_count].path, target_path);
        mount_registry[mount_count].node = fs_root_node;
        mount_count++;
    }

    // printf("[VFS]: Successfully grafted filesystem onto '%s'\n", target_path);
    return 0;
}

// Keep legacy wrapper for internal kernel initialization fallback if needed
void vfs_mount(fs_node_t *node)
{
    if (!fs_root) return;
    vfs_directory_t *root_dir = (vfs_directory_t *)fs_root->ptr;
    if (root_dir && root_dir->child_count < 128)
    {
        root_dir->children[root_dir->child_count++] = node;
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
    char current_path[256];
    strcpy(current_path, "/");

    uint32_t path_len = strlen(path);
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
            if (strcmp(current_path, "/") != 0) strcat(current_path, "/");
            strcat(current_path, token);

            fs_node_t *next_node = finddir_fs(current, token);
            if (!next_node)
                return NULL;

            /* Check registry for persistent mount points */
            fs_node_t *mounted = check_mount_registry(current_path);
            if (mounted) {
                next_node = mounted;
            }
            else if ((next_node->flags & VFS_MOUNTPOINT) &&
                next_node->mount)
            {
                // printf("DEBUG: this is a mount point = %s \n", token);
                next_node = next_node->mount;
            }

            current = next_node;
        }

        if (!next)
            break;
        token = next + 1;
    }

    return current;
}

fs_node_t *vfs_get_node_by_path(const char *path) {
    return vfs_lookup(path);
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
    task->fd_table[fd] = NULL;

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
    uint32_t read = read_fs(f->node, f->offset, size, buffer);
    f->offset += read;
    return (int)read;
}

int vfs_lseek(int fd, int offset, int whence)
{
    if (fd < 0 || fd >= MAX_FILES_PER_PROCESS || !currentTask->fd_table[fd])
        return -1;
    File *f = currentTask->fd_table[fd];
    switch (whence)
    {
    case 0: // SEEK_SET
        f->offset = offset;
        break;
    case 1: // SEEK_CUR
        f->offset += offset;
        break;
    case 2: // SEEK_END
        f->offset = f->node->length + offset;
        break;
    default:
        return -1;
    }
    return (int)f->offset;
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