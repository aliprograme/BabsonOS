#include "sync.h"
#include "util.h"
#include "kmalloc.h"

static Mutex kernel_mutexes[MAX_MUTEXES];
static int mutex_used[MAX_MUTEXES];

void mutex_init(Mutex* m)
{
    m->locked = 0;
    m->owner_tid = -1;
    m->waiters = NULL;
}

void mutex_lock(Mutex* m)
{
    while (__sync_lock_test_and_set(&m->locked, 1))
    {
        sleep_on(&m->waiters);
    }
    m->owner_tid = currentTask->id;
}

void mutex_unlock(Mutex* m)
{
    if (m->owner_tid != currentTask->id)
    {
        // Only the owner can unlock
        return;
    }

    m->owner_tid = -1;
    __sync_lock_release(&m->locked);
    wake_up(&m->waiters);
}

int sys_mutex_create(void)
{
    for (int i = 0; i < MAX_MUTEXES; i++)
    {
        if (!mutex_used[i])
        {
            mutex_used[i] = 1;
            mutex_init(&kernel_mutexes[i]);
            return i;
        }
    }
    return -1;
}

int sys_mutex_lock(int handle, void* regs)
{
    if (handle < 0 || handle >= MAX_MUTEXES || !mutex_used[handle])
        return -1;

    Mutex* m = &kernel_mutexes[handle];
    struct InterruptRegisters *r = (struct InterruptRegisters *)regs;

    if (__sync_lock_test_and_set(&m->locked, 1))
    {
        task_sleep(&m->waiters);
        // Retry the syscall when woken up. 
        // Do NOT modify r->eax here, as it must remain SYS_MUTEX_LOCK for the retry..
        r->eip -= 2;
        return (int)schedule((uint32_t)r);
    }
    
    m->owner_tid = currentTask->id;
    return 0;
}

int sys_mutex_unlock(int handle)
{
    if (handle < 0 || handle >= MAX_MUTEXES || !mutex_used[handle])
        return -1;

    mutex_unlock(&kernel_mutexes[handle]);
    return 0;
}

int sys_mutex_destroy(int handle)
{
    if (handle < 0 || handle >= MAX_MUTEXES || !mutex_used[handle])
        return -1;

    mutex_used[handle] = 0;
    return 0;
}
