#include "syscall.h"
#include "stdio.h"
#include "stdlib.h"

static int mutex;
static int counter = 0;

void thread_entry(void *arg)
{
    int id = (int)arg;
    for (int i = 0; i < 5; i++)
    {
        sys_mutex_lock(mutex);
        int val = counter;
        sys_print("Thread ");
        // We don't have a good way to print ints in sys_print yet, 
        // so just some visual markers
        if (id == 1) sys_print("A"); else sys_print("B");
        sys_print(": locked, incrementing\n");
        counter = val + 1;
        sys_mutex_unlock(mutex);
        sys_yield();
    }
    printf("Thread %d finished\n", id);
    sys_thread_exit();
}

int main(int argc, char **argv)
{
    sys_print("Threading test started\n");
    mutex = sys_mutex_create();
    
    void *stack1 = malloc(4096) + 4096;
    void *stack2 = malloc(4096) + 4096;

    int tid1 = sys_thread_create(thread_entry, (void*)1, stack1);
    int tid2 = sys_thread_create(thread_entry, (void*)2, stack2);

    sys_wait(tid1);
    sys_wait(tid2);

    printf("Main thread: Both threads finished. Final counter value is likely %d\n", counter);
    sys_mutex_destroy(mutex);
    return 0;
}
