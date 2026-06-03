#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

// Basic Color definitions (0xAARRGGBB)
#define COLOR_BLACK       0xFF000000
#define COLOR_WHITE       0xFFFFFFFF
#define COLOR_GREEN       0xFF00FF00
#define COLOR_SKY_BLUE    0xFF87CEEB
#define COLOR_DEEP_BLUE   0xFF00008B

void draw_browser_frame(const char* url) {
    int sw = 800, sh = 600;
    // Wallpaper background
    sys_gfx_gradient(0, 0, sw, sh, COLOR_SKY_BLUE, COLOR_DEEP_BLUE);
    
    // Main Browser Window
    sys_gfx_rect_rounded(40, 40, 720, 500, 12, 0xFFF5F5F5);
    
    // Address Bar Area
    sys_gfx_rect_rounded(40, 40, 720, 40, 12, 0xFFE0E0E0);
    sys_gfx_rect(40, 60, 720, 20, 0xFFE0E0E0, 1); // Square bottom of header
    
    // URL Box
    sys_gfx_rect_rounded(100, 50, 580, 20, 4, COLOR_WHITE);
    sys_gfx_text(110, 52, url, COLOR_BLACK);
    sys_gfx_text(50, 52, "< > R", COLOR_DARK_GREY);
}

void render_html_content(const char* html) {
    int x = 60;
    int y = 100;
    int line_height = 18;
    int max_y = 520;
    
    char line[128];
    int lp = 0;
    int in_tag = 0;

    for (int i = 0; html[i] && y < max_y; i++) {
        if (html[i] == '<') {
            in_tag = 1;
            continue;
        }
        if (html[i] == '>') {
            in_tag = 0;
            continue;
        }
        
        if (!in_tag) {
            if (html[i] == '\n' || lp >= 80) {
                line[lp] = '\0';
                sys_gfx_text(x, y, line, COLOR_BLACK);
                y += line_height;
                lp = 0;
            } else if (html[i] >= 32) {
                line[lp++] = html[i];
            }
        }
    }
    // Final line
    if (lp > 0 && y < max_y) {
        line[lp] = '\0';
        sys_gfx_text(x, y, line, COLOR_BLACK);
    }
}

int main(int argc, char **argv)
{
    const char *host = (argc > 1) ? argv[1] : "example.com";
    unsigned int ip  = 0;
 
    sys_clear();
    sys_print("Browser: Resolving ");
    sys_print(host);
    sys_print("...\n");
 
    if (sys_dns_resolve(host, &ip) < 0) {
        sys_print("Browser: DNS resolution failed\n");
        sys_exit();
    }
 
    draw_browser_frame(host);
    sys_gfx_text(60, 100, "Connecting to host...", COLOR_BLACK);
 
    int fd = sys_socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { sys_exit(); }
 
    if (sys_connect(fd, ip, 80) < 0) {
        sys_gfx_text(60, 120, "Connection failed!", 0xFFFF0000);
        sys_exit();
    }
 
    char req[256];
    strcpy(req, "GET / HTTP/1.0\r\nHost: ");
    strcat(req, host);
    strcat(req, "\r\nConnection: close\r\n\r\n");
    sys_send(fd, req, strlen(req));
 
    // Clear the "Connecting" text
    sys_gfx_rect(60, 100, 680, 400, 0xFFF5F5F5, 1);

    char *total_resp = malloc(4096);
    if (!total_resp) {
        sys_gfx_text(60, 120, "Memory allocation failed!", 0xFFFF0000);
        sys_close(fd);
        sys_exit();
    }

    int total_len = 0;
    char buf[512];
    int n;

    while ((n = sys_recv(fd, buf, sizeof(buf) - 1)) > 0) {
        if (total_len + n < 4095) {
            memcpy(total_resp + total_len, buf, n);
            total_len += n;
        }
    }
    total_resp[total_len] = '\0';
    sys_close(fd);

    // Render the response
    render_html_content(total_resp);
    free(total_resp);

    sys_gfx_text(40, 560, "Press any key to exit browser", COLOR_WHITE);
    
    while (!sys_kbhit()) {
        sys_yield();
    }
    
    char c;
    sys_read(0, &c, 1);
    sys_clear();
    return 0;
}
