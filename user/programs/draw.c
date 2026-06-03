#include "syscall.h"
#include "stdio.h"
#include "stdint.h"

int main() {
    sys_print("Initializing Graphics Demo (using official wrappers)...\n");
    
    // Clear screen
    sys_clear();

    // 1. Draw some lines
    for (int i = 0; i < 100; i += 10) {
        sys_gfx_line(100, 100 + i, 500, 200 + i, 0xFFFF0000); // Red
    }

    // 2. Draw some rectangles
    sys_gfx_rect(50, 50, 200, 150, 0xFF00FF00, 0); // Green outline
    sys_gfx_rect(300, 50, 100, 100, 0xFF0000FF, 1); // Blue filled

    // 3. Draw some circles
    sys_gfx_circle(150, 400, 50, 0xFFFFFF00, 0); // Yellow outline
    sys_gfx_circle(400, 400, 70, 0xFFFF00FF, 1); // Magenta filled

    // 4. Draw a "Window" manually using primitives
    sys_gfx_rect(500, 300, 250, 200, 0xFFAAAAAA, 1); // Grey bg
    sys_gfx_rect(502, 302, 246, 25, 0xFF0000AA, 1);  // Blue title bar

    sys_print("Graphics Demo Complete. Press ENTER to return to shell.\n");
    char c;
    sys_read(0, &c, 1);

    return 0;
}
