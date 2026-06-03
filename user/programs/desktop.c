#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdint.h"

// Basic Color definitions (0xAARRGGBB)
#define COLOR_BLACK       0xFF000000
#define COLOR_WHITE       0xFFFFFFFF
#define COLOR_RED         0xFFFF0000
#define COLOR_GREEN       0xFF00FF00
#define COLOR_BLUE        0xFF0000FF
#define COLOR_GREY        0xFFAAAAAA
#define COLOR_LIGHT_GREY  0xFFCCCCCC
#define COLOR_DARK_GREY   0xFF555555
#define COLOR_DESKTOP     0xFF008080 // Classic teal
#define COLOR_TITLE_BAR   0xFF0000AA
#define COLOR_TASKBAR     0xFFC0C0C0

void draw_window(int x, int y, int w, int h, const char* title) {
    // Window background
    sys_gfx_rect(x, y, w, h, COLOR_LIGHT_GREY, 1);
    
    // Outer border (beveled)
    sys_gfx_line(x, y, x + w - 1, y, COLOR_WHITE);
    sys_gfx_line(x, y, x, y + h - 1, COLOR_WHITE);
    sys_gfx_line(x + w - 1, y, x + w - 1, y + h - 1, COLOR_BLACK);
    sys_gfx_line(x, y + h - 1, x + w - 1, y + h - 1, COLOR_BLACK);

    // Title bar
    sys_gfx_rect(x + 2, y + 2, w - 4, 18, COLOR_TITLE_BAR, 1);
    
    // Title text
    if (title) {
        sys_gfx_text(x + 5, y + 4, title, COLOR_WHITE);
    }
}

void draw_taskbar(int screen_w, int screen_h) {
    int tb_h = 28;
    int y = screen_h - tb_h;
    
    // Taskbar background
    sys_gfx_rect(0, y, screen_w, tb_h, COLOR_TASKBAR, 1);
    
    // Top border
    sys_gfx_line(0, y, screen_w, y, COLOR_WHITE);
    
    // "Start" button
    sys_gfx_rect(2, y + 2, 60, tb_h - 4, COLOR_TASKBAR, 1);
    sys_gfx_line(2, y + 2, 61, y + 2, COLOR_WHITE);
    sys_gfx_line(2, y + 2, 2, y + tb_h - 3, COLOR_WHITE);
    sys_gfx_line(61, y + 2, 61, y + tb_h - 3, COLOR_DARK_GREY);
    sys_gfx_line(2, y + tb_h - 3, 61, y + tb_h - 3, COLOR_DARK_GREY);
    
    sys_gfx_text(10, y + 6, "Start", COLOR_BLACK);
}

int main() {
    int sw = 800;
    int sh = 600;

    sys_gfx_rect(0, 0, sw, sh, COLOR_DESKTOP, 1);
    draw_taskbar(sw, sh);

    draw_window(50, 50, 300, 150, "System Status");
    draw_window(400, 100, 300, 150, "Network Monitor");
    draw_window(100, 300, 500, 250, "BabsonOS Shell");
    sys_gfx_rect(105, 325, 490, 220, COLOR_BLACK, 1);

    char buf[64];
    
    while(1) {
        // Update Uptime in System Status window
        // We'll use a hacky way to "erase" old text by drawing a rect over it
        sys_gfx_rect(60, 80, 280, 20, COLOR_LIGHT_GREY, 1);
        
        // Use a placeholder for sys_uptime string for now as we don't have it easily
        // Let's just draw some static text + a counter for movement
        static int counter = 0;
        sprintf(buf, "Uptime: %d seconds", counter++);
        sys_gfx_text(60, 80, buf, COLOR_BLACK);

        // Update Network Stats
        sys_gfx_rect(410, 130, 280, 80, COLOR_LIGHT_GREY, 1);
        sys_gfx_text(410, 130, "Interface: e1000", COLOR_BLACK);
        sys_gfx_text(410, 150, "IP: 192.168.1.50", COLOR_BLACK);
        sys_gfx_text(410, 170, "Status: Online", COLOR_GREEN);

        // Draw a simulated cursor in the shell window
        static int blink = 0;
        sys_gfx_rect(110, 330, 10, 16, (blink++ % 2) ? COLOR_WHITE : COLOR_BLACK, 1);
        sys_gfx_text(110, 330, ">", COLOR_GREEN);

        // Check for exit key
        if (sys_kbhit()) {
            char c;
            sys_read(0, &c, 1);
            break;
        }

        // Small delay
        for (volatile int i = 0; i < 2000000; i++);
        sys_yield();
    }

    sys_clear();
    return 0;
}
