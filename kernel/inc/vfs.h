#ifndef VFS_H                    // Include guard: prevents multiple inclusions of this header
#define VFS_H                    // Define the guard macro to mark this file as included

#include "stdint.h"               // Include fixed-width integer types (uint32_t, uint8_t, etc..)

// --- Node Type Constants (bit flags for fs_node_t.flags) ---
#define VFS_FILE      0x01       // Regular file: contains data that can be read/written
#define VFS_DIRECTORY 0x02       // Directory: contains other fs_nodes (like a folder)
#define VFS_CHARDEVICE 0x03      // Character device: byte-stream hardware (e.g., serial port, keyboard)
#define VFS_BLOCKDEVICE 0x04     // Block device: block-addressable hardware (e.g., hard disk, SSD)
#define VFS_PIPE      0x05       // Pipe: IPC mechanism for unidirectional data flow between processes
#define VFS_SYMLINK   0x06       // Symbolic link: pointer/reference to another file path
#define VFS_MOUNTPOINT 0x08      // Mount point: directory where another filesystem is grafted on

// Forward declaration: tells compiler 'struct fs_node' exists before defining it
// Needed because function pointers below reference this struct in their signatures
struct fs_node;

// --- Function Pointer Types for Virtual File Operations ---
// Each filesystem driver (ext2, fat, etc.) provides its own implementations of these

// read_type_t: Reads 'size' bytes from 'node' starting at 'offset' into 'buffer'
// Returns: number of bytes actually read
typedef uint32_t (*read_type_t)(struct fs_node*, uint32_t, uint32_t, uint8_t*);

// write_type_t: Writes 'size' bytes from 'buffer' to 'node' starting at 'offset'
// Returns: number of bytes actually written
typedef uint32_t (*write_type_t)(struct fs_node*, uint32_t, uint32_t, uint8_t*);

typedef int (*mkdir_type_t)(struct fs_node*,const char *name, uint32_t);
typedef int (*touch_type_t)(struct fs_node*,const char *name, uint32_t);

// open_type_t: Called when a file is opened; allows driver to prepare resources (cache, locks)
typedef void (*open_type_t)(struct fs_node*);

// close_type_t: Called when a file is closed; allows driver to cleanup (flush buffers, release locks)
typedef void (*close_type_t)(struct fs_node*);

// readdir_type_t: Reads the directory entry at 'index' from directory 'node'
// Returns: pointer to dirent struct (caller must not free - typically static buffer)
typedef struct dirent* (*readdir_type_t)(struct fs_node*, uint32_t);

// finddir_type_t: Searches directory 'node' for child entry matching 'name'
// Returns: pointer to found fs_node, or NULL if not found
typedef struct fs_node* (*finddir_type_t)(struct fs_node*, char *name);

// --- Filesystem Node Structure ---
// Represents any file, directory, device, or special file in the VFS
typedef struct fs_node {
    char name[128];              // Human-readable filename (max 127 chars + null terminator)
    uint32_t mask;               // Permission bits (rwxrwxrwx style, e.g., 0755, 0644)
    uint32_t uid;                // User ID: owner of this file (for permission checks)
    uint32_t gid;                // Group ID: owning group (for permission checks)
    uint32_t flags;              // Node type (VFS_FILE, VFS_DIRECTORY, etc.) + attribute flags
    uint32_t inode;              // Inode number: unique identifier within the filesystem driver
    uint32_t length;             // File size in bytes (0 for directories, device-specific for devices)
    uint32_t impl;               // Implementation-specific value (driver-dependent, e.g., cache hints)
    
    // Virtual function table: pointers to the actual filesystem driver's functions.
    read_type_t read;            // Function to read data from this node
    write_type_t write;          // Function to write data to this node
    open_type_t open;            // Function called on open()
    close_type_t close;          // Function called on close()
    readdir_type_t readdir;      // Function to enumerate directory entries
    finddir_type_t finddir;      // Function to lookup child by name
    mkdir_type_t mkdir; // <--- Add this!
    touch_type_t touch;
    
    void *ptr;         // Special pointer: target node for symlinks, mounted root for mountpoints
    struct fs_node *mount;  // mounted fs root.
} fs_node_t;

// --- Directory Entry Structure ---
// Minimal info returned when reading a directory (POSIX-compatible)
struct dirent {
    char name[128];              // Name of the entry (filename within the directory)
    uint32_t ino;                // Inode number of the entry (required by POSIX readdir)
};

// --- Global VFS State ---
extern fs_node_t *fs_root;       // Pointer to the root filesystem node ("/" of the entire system)

// --- Per-Process File Descriptor Table ---
#define MAX_FILES_PER_PROCESS 32  // Maximum open files a single process can have simultaneously

// File descriptor structure: tracks an open file instance per process
typedef struct File {
    fs_node_t *node;             // Pointer to the underlying VFS node (the actual file)
    uint32_t offset;             // Current read/write cursor position within the file
    uint32_t flags;              // Open flags (read-only, write-only, append, etc.)
    int ref_count;               // Reference count for shared file descriptions (fork)
} File;

// --- Core VFS Functions (filesystem-agnostic wrappers) ---
// These dispatch to the appropriate driver via the function pointers in fs_node

// vfs_init(): Initializes the VFS subsystem; sets up fs_root and internal data structures
void vfs_init();

int vfs_mkdir(const char *path);
int vfs_touch(const char *path);

// vfs_mount(): Mounts a filesystem at 'node' (which must be a directory marked VFS_MOUNTPOINT)
// Replaces the directory's ptr to point to the mounted filesystem's root
void vfs_mount(fs_node_t *node);

int vfs_mount_to(const char *target_path, fs_node_t *fs_root_node);
// read_fs(): Reads 'size' bytes from 'node' at 'offset' into 'buffer' using node's read function
// Returns: bytes read, or 0 on error/end-of-file
uint32_t read_fs(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);

// write_fs(): Writes 'size' bytes from 'buffer' to 'node' at 'offset' using node's write function
// Returns: bytes written, or 0 on error
uint32_t write_fs(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer);

// open_fs(): Opens 'node' with specified permissions; calls driver's open() callback
// 'read' and 'write' are boolean flags (1/0) indicating requested access mode
void open_fs(fs_node_t *node, uint8_t read, uint8_t write);

// close_fs(): Closes 'node'; calls driver's close() callback to release resources
void close_fs(fs_node_t *node);

// readdir_fs(): Retrieves the directory entry at position 'index' from directory 'node'
// Returns: pointer to dirent, or NULL if index is out of bounds
struct dirent *readdir_fs(fs_node_t *node, uint32_t index);

// finddir_fs(): Searches for child named 'name' within directory 'node'
// Returns: pointer to found fs_node, or NULL if not found
fs_node_t *finddir_fs(fs_node_t *node, char *name);

// vfs_lookup(): Resolves an absolute path string to the corresponding fs_node
// Walks the directory tree from fs_root following each path component
// Returns: pointer to found node, or NULL if path doesn't exist
fs_node_t *vfs_lookup(const char *path);

fs_node_t *vfs_get_node_by_path(const char *path);
// --- Process-Level File Descriptor API ---
// These manage the per-process file descriptor table (struct File array)

// Forward declaration of Task struct (defined in scheduler/task header)
struct Task;

// vfs_open(): Opens file at 'path' with 'flags' (read/write mode), allocates a file descriptor
// Returns: non-negative fd number on success, -1 on error (file not found, permission denied, etc.)
int vfs_open(const char *path, uint32_t flags);

// vfs_close(): Closes file descriptor 'fd' for the current process
// Returns: 0 on success, -1 if fd is invalid or not open
int vfs_close(int fd);

// vfs_close_for_task(): Closes file descriptor 'fd' belonging to specific task 'task'
// Used by scheduler when cleaning up a dying process (closes all its files)
// Returns: 0 on success, -1 if fd invalid
int vfs_close_for_task(struct Task *task, int fd);

// vfs_read(): Reads up to 'size' bytes from file descriptor 'fd' into 'buffer'
// Reads from current offset, advances offset by bytes read
// Returns: bytes read, -1 on error (invalid fd, not open for reading)
int vfs_read(int fd, uint8_t *buffer, uint32_t size);
int vfs_lseek(int fd, int offset, int whence);

// vfs_write(): Writes 'size' bytes from 'buffer' to file descriptor 'fd'
// Writes at current offset, advances offset by bytes written
// Returns: bytes written, -1 on error (invalid fd, not open for writing, disk full)
int vfs_write(int fd, uint8_t *buffer, uint32_t size);

int sys_pipe(int pipefd[2]);
fs_node_t *init_ramdisk_vfs(void);
int ramdisk_create(const char *name);

#endif
// End of include guard