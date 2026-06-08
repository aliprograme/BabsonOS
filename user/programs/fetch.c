#include "syscall.h"
#include "string.h"
#include "stdlib.h"
#include "stdio.h"

#define BUFFER_SIZE 8192

typedef struct
{
    char data[BUFFER_SIZE];

    int write_pos;
    int read_pos;

    int finished;

    int mutex;

} SharedBuffer;

static SharedBuffer g_buf;
static int g_sock;

void printer_thread(void *arg)
{
    char local[512];

    while (1)
    {
        sys_mutex_lock(g_buf.mutex);

        int available =
            g_buf.write_pos -
            g_buf.read_pos;

        if (available > 0)
        {
            if (available > sizeof(local)-1)
                available = sizeof(local)-1;

            memcpy(
                local,
                &g_buf.data[g_buf.read_pos],
                available);

            g_buf.read_pos += available;

            sys_mutex_unlock(g_buf.mutex);

            local[available] = 0;

            sys_print(local);
        }
        else
        {
            int done = g_buf.finished;

            sys_mutex_unlock(g_buf.mutex);

            if (done)
                break;

            sys_yield();
        }
    }

    sys_thread_exit();
}

void downloader_thread(void *arg)
{
    char temp[512];

    while (1)
    {
        int n =
            sys_recv(
                g_sock,
                temp,
                sizeof(temp));

        if (n <= 0)
            break;

        while (1)
        {
            sys_mutex_lock(g_buf.mutex);

            int free_space =
                BUFFER_SIZE -
                g_buf.write_pos;

            if (free_space >= n)
            {
                memcpy(
                    &g_buf.data[g_buf.write_pos],
                    temp,
                    n);

                g_buf.write_pos += n;

                sys_mutex_unlock(g_buf.mutex);

                break;
            }

            sys_mutex_unlock(g_buf.mutex);

            sys_yield();
        }
    }

    sys_mutex_lock(g_buf.mutex);
    g_buf.finished = 1;
    sys_mutex_unlock(g_buf.mutex);

    sys_thread_exit();
}

int main(int argc, char **argv)
{
    const char *host =
        (argc > 1)
            ? argv[1]
            : "example.com";

    unsigned int ip = 0;

    sys_print("Resolving ");
    sys_print(host);
    sys_print("...\n");

    if (sys_dns_resolve(host, &ip) < 0)
    {
        sys_print("DNS failed\n");
        return -1;
    }

    int fd =
        sys_socket(
            AF_INET,
            SOCK_STREAM,
            0);

    if (fd < 0)
    {
        sys_print("socket failed\n");
        return -1;
    }

    if (sys_connect(fd, ip, 80) < 0)
    {
        sys_print("connect failed\n");
        return -1;
    }

    g_sock = fd;

    char req[256];

    strcpy(req,
        "GET / HTTP/1.0\r\nHost: ");

    strcat(req, host);

    strcat(req,
        "\r\nConnection: close\r\n\r\n");

    sys_send(fd, req, strlen(req));

    memset(&g_buf, 0, sizeof(g_buf));

    g_buf.mutex =
        sys_mutex_create();

    void *stack1 =
        malloc(4096) + 4096;

    void *stack2 =
        malloc(4096) + 4096;

    int dl_tid =
        sys_thread_create(
            downloader_thread,
            NULL,
            stack1);

    int pr_tid =
        sys_thread_create(
            printer_thread,
            NULL,
            stack2);

    sys_wait(dl_tid);
    sys_wait(pr_tid);

    sys_print(
        "\n\nDownload complete.\n");

    sys_mutex_destroy(
        g_buf.mutex);

    sys_close(fd);

    return 0;
}