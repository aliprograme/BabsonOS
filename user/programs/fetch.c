#include "syscall.h"
#include "string.h"
#include "stdlib.h"
#include "stdio.h"
 
int main(int argc, char **argv)
{
    const char *host = (argc > 1) ? argv[1] : "example.com";
    unsigned int ip  = 0;
 
    sys_print("Resolving ");
    sys_print(host);
    sys_print("...\n");
 
    if (sys_dns_resolve(host, &ip) < 0) {
        sys_print("DNS resolution failed\n");
        sys_exit();
    }
 
    // Print resolved IP.
    char ipstr[20];
    unsigned char *b = (unsigned char *)&ip;
    // ip is in wire byte order (little-endian uint32): b[0]=first octet.
    itoa(b[0], ipstr, 10); sys_print(ipstr); sys_print(".");
    itoa(b[1], ipstr, 10); sys_print(ipstr); sys_print(".");
    itoa(b[2], ipstr, 10); sys_print(ipstr); sys_print(".");
    itoa(b[3], ipstr, 10); sys_print(ipstr); sys_print("\n");
 
    sys_print("Connecting to port 80...\n");
 
    int fd = sys_socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { sys_print("socket() failed\n"); sys_exit(); }
 
    if (sys_connect(fd, ip, 80) < 0) {
        sys_print("connect() failed\n");
        sys_exit();
    }
 
    sys_print("Connected. Sending HTTP request...\n");
 
    char req[256];
    strcpy(req, "GET / HTTP/1.0\r\nHost: ");
    strcat(req, host);
    strcat(req, "\r\nConnection: close\r\n\r\n");
 
    sys_send(fd, req, strlen(req));
 
    sys_print("Response:\n");
    sys_print("----------------------------------------\n");
 
    char buf[512];
    int  n;
    while ((n = sys_recv(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        sys_print(buf);
    }
 
    sys_print("\n----------------------------------------\n");
    sys_close(fd);
    return 0;
}
