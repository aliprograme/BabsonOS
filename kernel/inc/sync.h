#ifndef SYNC_H
#define SYNC_H

#include "stdint.h"
#include "task.h"

typedef struct {
    int locked;
    int owner_tid;
    WaitQueue* waiters; // Linked list of waiting tasks
} Mutex;

#define MAX_MUTEXES 128

void mutex_init(Mutex* m);
void mutex_lock(Mutex* m);
void mutex_unlock(Mutex* m);

int sys_mutex_create(void);
int sys_mutex_lock(int handle, void* regs);
int sys_mutex_unlock(int handle);
int sys_mutex_destroy(int handle);

#endif
