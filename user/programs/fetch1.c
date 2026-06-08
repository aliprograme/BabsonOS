#include "syscall.h"
#include "string.h"
#include "stdlib.h"
#include "stdio.h"

#define MAX_DOWNLOADS 3
#define STACK_SIZE    4096

typedef struct
{
    const char *host;

    uint32_t bytes_received;

    int finished;
    int success;

    int mutex;

} DownloadJob;

static DownloadJob jobs[MAX_DOWNLOADS];

static void print_number(uint32_t n)
{
    char buf[32];
    itoa(n, buf, 10);
    sys_print(buf);
}

static void print_ip(uint32_t ip)
{
    char buf[16];

    unsigned char *b = (unsigned char *)&ip;

    itoa(b[0], buf, 10);
    sys_print(buf);
    sys_print(".");

    itoa(b[1], buf, 10);
    sys_print(buf);
    sys_print(".");

    itoa(b[2], buf, 10);
    sys_print(buf);
    sys_print(".");

    itoa(b[3], buf, 10);
    sys_print(buf);
}

static void download_thread(void *arg)
{
    DownloadJob *job = (DownloadJob *)arg;

    uint32_t ip = 0;

    sys_print("[");
    sys_print(job->host);
    sys_print("] Resolving...\n");

    if (sys_dns_resolve(job->host, &ip) < 0)
    {
        sys_print("[");
        sys_print(job->host);
        sys_print("] DNS failed\n");

        job->finished = 1;
        sys_thread_exit();
    }

    sys_print("[");
    sys_print(job->host);
    sys_print("] IP = ");

    print_ip(ip);

    sys_print("\n");

    int fd =
        sys_socket(
            AF_INET,
            SOCK_STREAM,
            0);

    if (fd < 0)
    {
        job->finished = 1;
        sys_thread_exit();
    }

    if (sys_connect(fd, ip, 80) < 0)
    {
        sys_print("[");
        sys_print(job->host);
        sys_print("] connect failed\n");

        sys_close(fd);

        job->finished = 1;
        sys_thread_exit();
    }

    char request[256];

    strcpy(request,
        "GET / HTTP/1.0\r\nHost: ");

    strcat(request, job->host);

    strcat(request,
        "\r\nConnection: close\r\n\r\n");

    sys_send(
        fd,
        request,
        strlen(request));

    char buffer[512];

    while (1)
    {
        int n =
            sys_recv(
                fd,
                buffer,
                sizeof(buffer));

        if (n <= 0)
            break;

        sys_mutex_lock(job->mutex);

        job->bytes_received += n;

        sys_mutex_unlock(job->mutex);

        sys_yield();
    }

    sys_close(fd);

    sys_mutex_lock(job->mutex);

    job->success = 1;
    job->finished = 1;

    sys_mutex_unlock(job->mutex);

    sys_print("[");
    sys_print(job->host);
    sys_print("] completed\n");

    sys_thread_exit();
}

static void status_thread(void *arg)
{
    (void)arg;

    while (1)
    {
        int all_done = 1;

        sys_print("\n===== DOWNLOAD STATUS =====\n");

        for (int i = 0; i < MAX_DOWNLOADS; i++)
        {
            sys_mutex_lock(jobs[i].mutex);

            sys_print(jobs[i].host);
            sys_print(" : ");

            print_number(jobs[i].bytes_received);

            sys_print(" bytes");

            if (jobs[i].finished)
            {
                sys_print(" [DONE]");
            }
            else
            {
                sys_print(" [RUNNING]");
                all_done = 0;
            }

            sys_print("\n");

            sys_mutex_unlock(jobs[i].mutex);
        }

        sys_print("===========================\n");

        if (all_done)
            break;

        for (int i = 0; i < 100; i++)
            sys_yield();
    }

    sys_thread_exit();
}

int main(int argc, char **argv)
{
    const char *default_hosts[MAX_DOWNLOADS] =
    {
        "example.com",
        "kernel.org",
        "openai.com"
    };

    for (int i = 0; i < MAX_DOWNLOADS; i++)
    {
        memset(&jobs[i], 0, sizeof(DownloadJob));

        jobs[i].host =
            (argc > i + 1)
                ? argv[i + 1]
                : default_hosts[i];

        jobs[i].mutex =
            sys_mutex_create();
    }

    void *stacks[MAX_DOWNLOADS + 1];

    for (int i = 0; i < MAX_DOWNLOADS + 1; i++)
    {
        stacks[i] =
            malloc(STACK_SIZE) +
            STACK_SIZE;
    }

    int tids[MAX_DOWNLOADS];

    for (int i = 0; i < MAX_DOWNLOADS; i++)
    {
        tids[i] =
            sys_thread_create(
                download_thread,
                &jobs[i],
                stacks[i]);
    }

    int status_tid =
        sys_thread_create(
            status_thread,
            NULL,
            stacks[MAX_DOWNLOADS]);

    for (int i = 0; i < MAX_DOWNLOADS; i++)
    {
        sys_wait(tids[i]);
    }

    sys_wait(status_tid);

    sys_print("\n");
    sys_print("=================================\n");
    sys_print("FINAL RESULTS\n");
    sys_print("=================================\n");

    for (int i = 0; i < MAX_DOWNLOADS; i++)
    {
        sys_print(jobs[i].host);
        sys_print(" -> ");

        print_number(jobs[i].bytes_received);

        sys_print(" bytes");

        if (jobs[i].success)
            sys_print(" [SUCCESS]");
        else
            sys_print(" [FAILED]");

        sys_print("\n");

        sys_mutex_destroy(
            jobs[i].mutex);
    }

    sys_print("=================================\n");

    return 0;
}