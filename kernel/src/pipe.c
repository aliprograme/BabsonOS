#include "vfs.h"
#include "kmalloc.h"
#include "util.h"
#include "task.h"

#define PIPE_SIZE 4096

typedef struct {
    uint8_t buffer[PIPE_SIZE];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    int ref_count;
} Pipe;

static uint32_t pipe_read(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    Pipe *p = (Pipe *)node->impl;
    (void)offset;

    uint32_t bytes_read = 0;
    while (bytes_read < size) {
        if (p->count == 0) {
            // Pipe is empty. 
            // In a better kernel, we would block.
            // For now, return what we have or yield if we have nothing.
            if (bytes_read > 0) return bytes_read;
            
            // If all writers are closed, return 0 (EOF)
            // Wait, we need to track reader/writer counts.
            // For simplicity, let's just yield.
            __asm__ volatile("int $0x80" : : "a"(15)); // sys_yield
            continue;
        }

        buffer[bytes_read++] = p->buffer[p->tail];
        p->tail = (p->tail + 1) % PIPE_SIZE;
        p->count--;
    }
    return bytes_read;
}

static uint32_t pipe_write(fs_node_t *node, uint32_t offset, uint32_t size, uint8_t *buffer) {
    Pipe *p = (Pipe *)node->impl;
    (void)offset;

    uint32_t bytes_written = 0;
    while (bytes_written < size) {
        if (p->count == PIPE_SIZE) {
            // Pipe is full. Yield.
            __asm__ volatile("int $0x80" : : "a"(15)); // sys_yield
            continue;
        }

        p->buffer[p->head] = buffer[bytes_written++];
        p->head = (p->head + 1) % PIPE_SIZE;
        p->count++;
    }
    return bytes_written;
}

static void pipe_close(fs_node_t *node) {
    Pipe *p = (Pipe *)node->impl;
    p->ref_count--;
    if (p->ref_count <= 0) {
        kfree(p);
    }
    kfree(node);
}

int sys_pipe(int pipefd[2]) {
    Pipe *p = (Pipe *)kmalloc(sizeof(Pipe));
    p->head = p->tail = p->count = 0;
    p->ref_count = 2; // One for read end, one for write end

    fs_node_t *read_node = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(read_node, 0, sizeof(fs_node_t));
    strcpy(read_node->name, "pipe_read");
    read_node->flags = VFS_PIPE;
    read_node->read = pipe_read;
    read_node->close = pipe_close;
    read_node->impl = (uint32_t)p;

    fs_node_t *write_node = (fs_node_t *)kmalloc(sizeof(fs_node_t));
    memset(write_node, 0, sizeof(fs_node_t));
    strcpy(write_node->name, "pipe_write");
    write_node->flags = VFS_PIPE;
    write_node->write = pipe_write;
    write_node->close = pipe_close;
    write_node->impl = (uint32_t)p;

    int fd1 = -1, fd2 = -1;
    for (int i = 0; i < MAX_FILES_PER_PROCESS; i++) {
        if (currentTask->fd_table[i] == NULL) {
            if (fd1 == -1) fd1 = i;
            else if (fd2 == -1) { fd2 = i; break; }
        }
    }

    if (fd1 == -1 || fd2 == -1) {
        kfree(p); kfree(read_node); kfree(write_node);
        return -1;
    }

    File *f1 = (File *)kmalloc(sizeof(File));
    f1->node = read_node;
    f1->offset = 0;
    f1->ref_count = 1;
    currentTask->fd_table[fd1] = f1;

    File *f2 = (File *)kmalloc(sizeof(File));
    f2->node = write_node;
    f2->offset = 0;
    f2->ref_count = 1;
    currentTask->fd_table[fd2] = f2;

    pipefd[0] = fd1;
    pipefd[1] = fd2;
    return 0;
}
