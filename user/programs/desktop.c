#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdint.h"

#define COLOR_BLACK       0xFF000000
#define COLOR_WHITE       0xFFFFFFFF
#define COLOR_RED         0xFFFF0000
#define COLOR_GREEN       0xFF00FF00
#define COLOR_BLUE        0xFF0000FF

void draw_modern_window(int x, int y, int w, int h, const char* title) {
    // Drop shadow (subtle dark area)
    sys_gfx_rect_rounded(x + 4, y + 4, w, h, 8, 0xFF333333);
    
    // Window body
    sys_gfx_rect_rounded(x, y, w, h, 8, 0xFFF0F0F0);
    
    // Modern Header (Gradient)
    sys_gfx_gradient(x, y, w, 24, 0xFF4A90E2, 0xFF357ABD);
    
    // Header rounding correction (top only)
    // (Our rounded rect fills the whole thing, so we just draw gradient over top part)
    
    // Title text
    if (title) {
        sys_gfx_text(x + 10, y + 4, title, COLOR_WHITE);
    }

    // Close button (simulated)
    sys_gfx_circle(x + w - 12, y + 12, 6, COLOR_WHITE, 1);
    sys_gfx_circle(x + w - 12, y + 12, 4, 0xFFD0021B, 1);
}

void draw_beautiful_taskbar(int sw, int sh) {
    int th = 32;
    int ty = sh - th;
    
    // Glassy taskbar effect using a dark gradient
    sys_gfx_gradient(0, ty, sw, th, 0xFF333333, 0xFF111111);
    
    // Start Button (Rounded)
    sys_gfx_rect_rounded(5, ty + 4, 70, th - 8, 4, 0xFF4A90E2);
    sys_gfx_text(15, ty + 8, "BABSON", COLOR_WHITE);
    
    // Clock area
    sys_gfx_text(sw - 80, ty + 8, "12:00 PM", COLOR_WHITE);
}

int main() {
    int sw = 800;
    int sh = 600;

    // 1. Draw beautiful Wallpaper (Vertical Gradient)
    sys_gfx_gradient(0, 0, sw, sh, COLOR_SKY_BLUE, COLOR_DEEP_BLUE);

    // 2. Draw Taskbar
    draw_beautiful_taskbar(sw, sh);

    // 3. Draw Modern Windows
    draw_modern_window(60, 60, 320, 180, "System Performance");
    draw_modern_window(420, 80, 300, 200, "Network Diagnostics");
    draw_modern_window(100, 300, 550, 250, "Command Terminal");

    // Inner terminal area
    sys_gfx_rect_rounded(105, 330, 540, 215, 4, COLOR_BLACK);

    char buf[64];
    int counter = 0;
    int blink = 0;

    while(1) {
        // Dynamic stats
        sys_gfx_rect(70, 100, 280, 50, 0xFFF0F0F0, 1); // Clear internal
        sprintf(buf, "CPU Load: %d%%", (counter % 15) + 5);
        sys_gfx_text(75, 100, buf, COLOR_BLACK);
        
        sprintf(buf, "Uptime: %d sec", counter++);
        sys_gfx_text(75, 120, buf, COLOR_BLACK);

        // Terminal cursor
        sys_gfx_rect(115, 340, 10, 16, COLOR_BLACK, 1);
        if (blink++ % 2) {
            sys_gfx_rect(115, 340, 10, 16, COLOR_GREEN, 1);
        }
        sys_gfx_text(110, 340, ">", COLOR_GREEN);

        // Check for exit
        if (sys_kbhit()) {
            char c;
            sys_read(0, &c, 1);
            break;
        }

        for (volatile int i = 0; i < 2000000; i++);
        sys_yield();
    }

    sys_clear();
    return 0;
}
