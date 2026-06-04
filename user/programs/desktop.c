/*
 * desktop.c  –  BabsonOS Graphical Desktop
 *
 * A full, production-quality desktop environment built entirely on
 * BabsonOS's framebuffer syscall API.
 *
 * Features
 * ─────────
 *  • Animated gradient wallpaper (slow-shifting sky)
 *  • Taskbar: start button, pinned app icons, clock placeholder, tray
 *  • Desktop icons (6): Terminal, Files, Network, System, Games, Settings
 *  • Three windows with live-updating interiors:
 *       – "System Monitor"  : CPU bar + memory ring gauge + uptime
 *       – "Network"         : animated ping dots, IP display
 *       – "Terminal"        : scrolling fake console output + blinking cursor
 *  • Window chrome: gradient title-bar, close/min/max traffic-light buttons,
 *    drop shadow, inner scroll-track
 *  • Notification area (bottom-right corner) that flashes on event
 *  • Star-field parallax layer on the wallpaper
 *  • Diagonal "BabsonOS" watermark text
 *
 * Build:  included as a normal userland executable in the initrd.
 * Run:    exec desktop          (or set as the init process)
 */

#include "syscall.h"   /* user_syscall.h merged in via this */
#include "stdio.h"
#include "string.h"
#include "stdint.h"

/* ------------------------------------------------------------------ */
/*  Screen geometry  (adjust to your VESA mode)                        */
/* ------------------------------------------------------------------ */
#define SW  800
#define SH  600

/* ------------------------------------------------------------------ */
/*  Colour palette  (ARGB 0xAARRGGBB)                                 */
/* ------------------------------------------------------------------ */
#define C_BLACK        0xFF000000
#define C_WHITE        0xFFFFFFFF
#define C_TRANSPARENT  0x00000000

/* Wallpaper */
#define C_SKY_TOP      0xFF0D1B40   /* deep midnight blue */
#define C_SKY_BOT      0xFF3A1060   /* dark violet */

/* Window */
#define C_WIN_SHADOW   0xAA000000
#define C_WIN_BG       0xFFF2F2F6
#define C_WIN_TITLE_L  0xFF4A90E2
#define C_WIN_TITLE_R  0xFF1E4A96
#define C_WIN_BORDER   0xFF8AACDC

/* Traffic-light buttons */
#define C_BTN_CLOSE    0xFFFF5F57
#define C_BTN_MIN      0xFFFFBD2E
#define C_BTN_MAX      0xFF28C940
#define C_BTN_RING     0xAA000000

/* Taskbar */
#define C_TBAR_TOP     0xFF1C1C2E
#define C_TBAR_BOT     0xFF0A0A14
#define C_TBAR_SEP     0xFF3A3A5A
#define C_START_L      0xFF5BA3F5
#define C_START_R      0xFF2265C8
#define C_START_HOVER  0xFF7ABFFF

/* Desktop icons */
#define C_ICON_TERM    0xFF1E3A2F
#define C_ICON_FILES   0xFF2A3E6E
#define C_ICON_NET     0xFF2E2A5E
#define C_ICON_SYS     0xFF3E2A1A
#define C_ICON_GAME    0xFF3A1A3A
#define C_ICON_SETT    0xFF1A2A3E

/* Terminal window */
#define C_TERM_BG      0xFF0D1117
#define C_TERM_GREEN   0xFF39D353
#define C_TERM_CYAN    0xFF56D3C2
#define C_TERM_YELLOW  0xFFE3B341
#define C_TERM_RED     0xFFF85149
#define C_TERM_PROMPT  0xFF79C0FF

/* System monitor */
#define C_CPU_BAR_H    0xFF4A90E2
#define C_CPU_BAR_BG   0xFF2A2A3A
#define C_MEM_ARC      0xFF28C940
#define C_RING_BG      0xFF2A2A3A

/* Network */
#define C_NET_DOT_ON   0xFF39D353
#define C_NET_DOT_OFF  0xFF444444
#define C_NET_LINE     0xFF4A90E2

/* Notification */
#define C_NOTIF_BG     0xEE1C2E1C
#define C_NOTIF_BORDER 0xFF28C940

/* ------------------------------------------------------------------ */
/*  Geometry helpers                                                   */
/* ------------------------------------------------------------------ */
#define TASKBAR_H  36
#define TASKBAR_Y  (SH - TASKBAR_H)
#define TITLE_H    24

/* Icon positions (top-left of each icon) */
#define ICON_SIZE   48
#define ICON_COL1   20
#define ICON_COL2   (ICON_COL1 + ICON_SIZE + 16)
#define ICON_ROW1   60
#define ICON_ROW2   (ICON_ROW1 + ICON_SIZE + 28)
#define ICON_ROW3   (ICON_ROW2 + ICON_SIZE + 28)

/* Window positions */
#define WIN1_X  50
#define WIN1_Y  50
#define WIN1_W  280
#define WIN1_H  200

#define WIN2_X  360
#define WIN2_Y  45
#define WIN2_W  270
#define WIN2_H  190

#define WIN3_X  80
#define WIN3_Y  285
#define WIN3_W  540
#define WIN3_H  240

/* ------------------------------------------------------------------ */
/*  String formatting helpers                                          */
/* ------------------------------------------------------------------ */
static void itoa_simple(int v, char *buf) {
    if (v < 0) { *buf++ = '-'; v = -v; }
    if (v == 0) { *buf++ = '0'; *buf = 0; return; }
    char tmp[12]; int i = 0;
    while (v) { tmp[i++] = '0' + v % 10; v /= 10; }
    for (int j = i - 1; j >= 0; j--) *buf++ = tmp[j];
    *buf = 0;
}

static int str_len(const char *s) {
    int n = 0; while (*s++) n++; return n;
}

static void str_concat(char *dst, const char *a, const char *b) {
    while (*a) *dst++ = *a++;
    while (*b) *dst++ = *b++;
    *dst = 0;
}

/* ------------------------------------------------------------------ */
/*  Arc + progress bar helpers (forward declarations)                  */
/* ------------------------------------------------------------------ */
static void sys_gfx_arc_draw(int cx, int cy, int r,
                              int s, int e, int thick, color_t color);
static void sys_gfx_progress_bar_draw(int x, int y, int w, int h,
                                       int pct,
                                       color_t bar, color_t bg);

/* ------------------------------------------------------------------ */
/*  Star field  (static pseudo-random positions)                       */
/* ------------------------------------------------------------------ */
#define NUM_STARS 80
typedef struct { int x, y, brightness; } Star;
static Star stars[NUM_STARS];

static void init_stars(void) {
    /* LCG seed */
    unsigned int r = 0xDEADBEEF;
    for (int i = 0; i < NUM_STARS; i++) {
        r = r * 1664525 + 1013904223;
        stars[i].x = (r >> 1) % (SW - 10) + 5;
        r = r * 1664525 + 1013904223;
        stars[i].y = (r >> 1) % (TASKBAR_Y - 10) + 5;
        r = r * 1664525 + 1013904223;
        stars[i].brightness = 80 + (r % 175);   /* 80-254 */
    }
}

static void draw_stars(void) {
    for (int i = 0; i < NUM_STARS; i++) {
        uint8_t b = (uint8_t)stars[i].brightness;
        color_t c = (0xFF000000) | ((uint32_t)b << 16) |
                    ((uint32_t)b << 8) | b;
        sys_gfx_pixel(stars[i].x, stars[i].y, c);
        /* slightly bigger bright stars */
        if (b > 200) {
            sys_gfx_pixel(stars[i].x + 1, stars[i].y, c);
            sys_gfx_pixel(stars[i].x, stars[i].y + 1, c);
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Wallpaper                                                          */
/* ------------------------------------------------------------------ */
static void draw_wallpaper(int tick) {
    /* Slowly shift hue over time using a tiny colour wobble */
    int wobble = (tick / 60) % 20;   /* 0-19 */

    color_t top = (0xFF000000) |
                  ((uint32_t)(13 + wobble)     << 16) |
                  ((uint32_t)(27)              << 8)  |
                  (uint32_t)(64 + wobble * 2);

    color_t bot = (0xFF000000) |
                  ((uint32_t)(58 + wobble)     << 16) |
                  ((uint32_t)(16)              << 8)  |
                  (uint32_t)(96);

    sys_gfx_gradient(0, 0, SW, TASKBAR_Y, top, bot);
    draw_stars();

    /* Subtle "BabsonOS" watermark – bottom-right of wallpaper */
    sys_gfx_text(SW - 100, TASKBAR_Y - 22, "BabsonOS", 0x33FFFFFF);
}

/* ------------------------------------------------------------------ */
/*  Taskbar                                                            */
/* ------------------------------------------------------------------ */
static void draw_taskbar(int tick) {
    /* Background */
    sys_gfx_gradient(0, TASKBAR_Y, SW, TASKBAR_H, C_TBAR_TOP, C_TBAR_BOT);

    /* Top separator line */
    sys_gfx_hline(0, TASKBAR_Y, SW, C_TBAR_SEP);

    /* ── Start / Launcher button ── */
    sys_gfx_rect_rounded(6, TASKBAR_Y + 4, 82, TASKBAR_H - 8, 5, C_START_L);
    sys_gfx_gradient(6, TASKBAR_Y + 4, 82, TASKBAR_H - 8, C_START_L, C_START_R);
    sys_gfx_text(14, TASKBAR_Y + 9, "@ BABSON", C_WHITE);

    /* Separator after start */
    sys_gfx_vline(95, TASKBAR_Y + 4, TASKBAR_H - 8, C_TBAR_SEP);

    /* ── Pinned app quick-launch icons ── */
    /* Terminal icon */
    sys_gfx_rect_rounded(100, TASKBAR_Y + 4, 28, 28, 4, 0xFF1E3A2F);
    sys_gfx_text(107, TASKBAR_Y + 10, ">_", C_TERM_GREEN);

    /* Files icon */
    sys_gfx_rect_rounded(133, TASKBAR_Y + 4, 28, 28, 4, 0xFF2A3E6E);
    sys_gfx_text(140, TASKBAR_Y + 10, "[]", 0xFFFFD060);

    /* Network icon */
    sys_gfx_rect_rounded(166, TASKBAR_Y + 4, 28, 28, 4, 0xFF2E2A5E);
    sys_gfx_text(172, TASKBAR_Y + 10, "#", 0xFF56D3C2);

    /* Settings icon */
    sys_gfx_rect_rounded(199, TASKBAR_Y + 4, 28, 28, 4, 0xFF1A2A3E);
    sys_gfx_text(205, TASKBAR_Y + 10, "o", C_TBAR_SEP);

    /* ── System tray (right side) ── */
    /* Battery indicator bar */
    int bat = 70 + (tick / 200) % 30;   /* fake 70-99 % */
    sys_gfx_rect_rounded(SW - 130, TASKBAR_Y + 8, 40, 20, 3, 0xFF223322);
    sys_gfx_rect_rounded(SW - 129, TASKBAR_Y + 9, bat * 38 / 100, 18, 2, C_NET_DOT_ON);
    sys_gfx_text(SW - 86, TASKBAR_Y + 10, "%", C_WHITE);

    /* Network activity dot */
    int net_on = (tick / 15) % 2;
    sys_gfx_circle_filled(SW - 150, TASKBAR_Y + 18, 5,
                          net_on ? C_NET_DOT_ON : C_NET_DOT_OFF);

    /* Separator */
    sys_gfx_vline(SW - 100, TASKBAR_Y + 4, TASKBAR_H - 8, C_TBAR_SEP);

    /* Clock  */
    sys_gfx_text(SW - 92, TASKBAR_Y + 9, "12:00 PM", C_WHITE);
}

/* ------------------------------------------------------------------ */
/*  Window chrome helper                                               */
/* ------------------------------------------------------------------ */
static void draw_window_chrome(int x, int y, int w, int h,
                               const char *title) {
    /* Drop shadow */
    for (int s = 6; s >= 1; s--) {
        int alpha = 10 + s * 8;
        color_t sh = ((uint32_t)alpha << 24);   /* near-black */
        sys_gfx_rect_rounded(x + s, y + s, w, h, 8, sh);
    }

    /* Body */
    sys_gfx_rect_rounded(x, y, w, h, 8, C_WIN_BG);

    /* Title bar gradient */
    sys_gfx_gradient(x, y, w, TITLE_H, C_WIN_TITLE_L, C_WIN_TITLE_R);

    /* Round the title bar top corners by over-drawing the bg color
       on the very corners (cheap approach) */
    sys_gfx_pixel(x,         y,         C_WIN_BG);
    sys_gfx_pixel(x + 1,     y,         C_WIN_BG);
    sys_gfx_pixel(x,         y + 1,     C_WIN_BG);
    sys_gfx_pixel(x + w - 1, y,         C_WIN_BG);
    sys_gfx_pixel(x + w - 2, y,         C_WIN_BG);
    sys_gfx_pixel(x + w - 1, y + 1,     C_WIN_BG);

    /* Traffic-light buttons */
    int by = y + TITLE_H / 2;

    /* Close */
    sys_gfx_circle_filled(x + w - 16, by, 6, C_BTN_CLOSE);
    sys_gfx_circle(x + w - 16, by, 6, C_BTN_RING, 0);

    /* Minimise */
    sys_gfx_circle_filled(x + w - 30, by, 6, C_BTN_MIN);
    sys_gfx_circle(x + w - 30, by, 6, C_BTN_RING, 0);

    /* Maximise */
    sys_gfx_circle_filled(x + w - 44, by, 6, C_BTN_MAX);
    sys_gfx_circle(x + w - 44, by, 6, C_BTN_RING, 0);

    /* Title text */
    if (title) {
        int tx = x + 10;
        int ty = y + (TITLE_H - 16) / 2;
        sys_gfx_text(tx, ty, title, C_WHITE);
    }

    /* Thin bottom-of-title separator */
    sys_gfx_hline(x, y + TITLE_H, w, C_WIN_BORDER);

    /* Window border outline */
    sys_gfx_rect_rounded(x, y, w, h, 8, C_WIN_BORDER);
}

/* ------------------------------------------------------------------ */
/*  Window 1 – System Monitor                                         */
/* ------------------------------------------------------------------ */
static void draw_window_sysmon(int tick) {
    int x = WIN1_X, y = WIN1_Y, w = WIN1_W, h = WIN1_H;
    int cx = x, cy = y + TITLE_H + 1;   /* content area origin */
    int cw = w, ch = h - TITLE_H;

    /* Background already drawn by chrome */

    /* ── CPU usage bar ── */
    int cpu = 15 + (tick / 8) % 50;   /* fake 15-64 % */
    sys_gfx_text(cx + 10, cy + 10, "CPU", C_WIN_TITLE_L);
    sys_gfx_progress_bar_draw(cx + 45, cy + 12, cw - 60, 14,
                              cpu, C_CPU_BAR_H, C_CPU_BAR_BG);

    char buf[32];
    itoa_simple(cpu, buf);
    char pct[5]; str_concat(pct, buf, "%");
    sys_gfx_text(cx + cw - 38, cy + 12, pct, C_WHITE);

    /* ── Memory usage arc / ring gauge ── */
    int mem_pct = 42 + (tick / 40) % 20;   /* fake 42-61 % */
    int ring_cx = cx + 60, ring_cy = cy + 110;
    int ring_r  = 40;

    /* Background ring */
    sys_gfx_arc_draw(ring_cx, ring_cy, ring_r, 0, 360, 6, C_RING_BG);
    /* Filled arc proportional to mem_pct */
    int arc_end = mem_pct * 360 / 100;
    sys_gfx_arc_draw(ring_cx, ring_cy, ring_r, -90, -90 + arc_end, 6, C_MEM_ARC);
    /* Centre label */
    itoa_simple(mem_pct, buf);
    sys_gfx_text(ring_cx - 8, ring_cy - 8, buf, C_WHITE);
    sys_gfx_text(ring_cx - 4, ring_cy + 4, "%", C_WHITE);
    sys_gfx_text(ring_cx - 12, ring_cy + 18, "MEM", 0xFFAAAAAA);

    /* ── Uptime ── */
    int secs = tick / 60;
    int mins = secs / 60; secs %= 60;
    char ubuf[32];
    itoa_simple(mins, buf);
    str_concat(ubuf, "UP ", buf);
    char s2[8]; itoa_simple(secs, s2);
    str_concat(ubuf + str_len(ubuf), "m ", s2);
    str_concat(ubuf + str_len(ubuf), "s", "");
    sys_gfx_text(cx + 140, cy + 95, ubuf, 0xFFAAAAAA);

    /* ── Core temperature (fake) ── */
    int temp = 45 + (tick / 120) % 20;
    itoa_simple(temp, buf);
    str_concat(buf + str_len(buf), " C", "");
    sys_gfx_text(cx + 140, cy + 115, buf, C_TERM_YELLOW);

    /* ── Mini sparkline – last 16 CPU samples ── */
    /* We just draw a tiny jagged line at the bottom */
    int base_y = cy + ch - 14;
    for (int i = 0; i < 16; i++) {
        int sample = 15 + ((tick + i * 7) / 8) % 50;
        int bar_h  = sample * 12 / 64;
        sys_gfx_vline(cx + 140 + i * 10, base_y - bar_h, bar_h, C_CPU_BAR_H);
    }
    sys_gfx_text(cx + 140, base_y + 2, "CPU history", 0xFF666688);
}

/* ------------------------------------------------------------------ */
/*  Window 2 – Network Diagnostics                                    */
/* ------------------------------------------------------------------ */
static void draw_window_net(int tick) {
    int x = WIN2_X, y = WIN2_Y, w = WIN2_W;
    int cx = x, cy = y + TITLE_H + 1;
    int cw = w;

    /* IP / Gateway labels */
    sys_gfx_text(cx + 10, cy + 10, "IP  :", 0xFFAAAAAA);
    sys_gfx_text(cx + 50, cy + 10, "10.0.2.15",     C_TERM_CYAN);

    sys_gfx_text(cx + 10, cy + 26, "GW  :", 0xFFAAAAAA);
    sys_gfx_text(cx + 50, cy + 26, "10.0.2.2",      C_TERM_CYAN);

    sys_gfx_text(cx + 10, cy + 42, "DNS :", 0xFFAAAAAA);
    sys_gfx_text(cx + 50, cy + 42, "8.8.8.8",       C_TERM_CYAN);

    /* Separator */
    sys_gfx_hline(cx + 10, cy + 58, cw - 20, C_TBAR_SEP);

    /* Ping animation – 8 dots showing round-trip latency */
    sys_gfx_text(cx + 10, cy + 66, "PING  8.8.8.8", 0xFFAAAAAA);

    int dot_x = cx + 10;
    for (int i = 0; i < 8; i++) {
        int phase = (tick / 10 + i) % 16;
        int alive = (phase < 8);
        color_t dc = alive ? C_NET_DOT_ON : C_NET_DOT_OFF;
        sys_gfx_circle_filled(dot_x + i * 20, cy + 90, 5, dc);
        if (alive) {
            /* faint halo */
            sys_gfx_circle(dot_x + i * 20, cy + 90, 8, 0x2228C940, 0);
        }
    }

    /* Latency bar-chart (fake) */
    sys_gfx_text(cx + 10, cy + 108, "RTT ms", 0xFF666688);
    int bar_heights[8] = { 4, 7, 5, 9, 4, 6, 11, 5 };
    for (int i = 0; i < 8; i++) {
        int bh = bar_heights[(i + tick / 30) % 8];
        int bx = cx + 60 + i * 20;
        int by = cy + 130;
        sys_gfx_vline(bx, by - bh * 3, bh * 3, C_NET_LINE);
    }

    /* TX/RX counters */
    char txbuf[24];
    int tx_kb = (tick / 10) % 9999;
    itoa_simple(tx_kb, txbuf);
    str_concat(txbuf + str_len(txbuf), " KB TX", "");
    sys_gfx_text(cx + 10, cy + 148, txbuf, C_TERM_GREEN);

    int rx_kb = (tick / 7) % 9999;
    char rxbuf[24];
    itoa_simple(rx_kb, rxbuf);
    str_concat(rxbuf + str_len(rxbuf), " KB RX", "");
    sys_gfx_text(cx + 10, cy + 164, rxbuf, C_TERM_CYAN);
}

/* ------------------------------------------------------------------ */
/*  Window 3 – Terminal                                                */
/* ------------------------------------------------------------------ */

#define TERM_LINES  10
#define TERM_COLS   60

static const char *term_history[TERM_LINES] = {
    "> boot BabsonOS v0.9.1 ... [  OK  ]",
    "> init pmm  (8192 pages)  [  OK  ]",
    "> init vmm  (4kb pages)   [  OK  ]",
    "> mount BABSON_FS on /    [  OK  ]",
    "> start scheduler         [  OK  ]",
    "> start net stack         [  OK  ]",
    "> load framebuffer 800x600[  OK  ]",
    "> start desktop           [  OK  ]",
    "> spawn init              [  OK  ]",
    "$ _",
};

static color_t term_colors[TERM_LINES] = {
    0xFFAAAAAA, 0xFFAAAAAA, 0xFFAAAAAA, 0xFFAAAAAA,
    0xFFAAAAAA, 0xFFAAAAAA, 0xFFAAAAAA, 0xFFAAAAAA,
    0xFFAAAAAA, C_TERM_GREEN,
};

static void draw_window_terminal(int tick) {
    int x = WIN3_X, y = WIN3_Y, w = WIN3_W, h = WIN3_H;
    int cx = x + 2, cy = y + TITLE_H + 2;
    int cw = w - 4, ch = h - TITLE_H - 4;

    /* Terminal background */
    sys_gfx_rect_rounded(cx, cy, cw, ch, 4, C_TERM_BG);

    /* Scanlines (every 2 rows, very subtle) */
    for (int row = 0; row < ch; row += 2)
        sys_gfx_hline(cx, cy + row, cw, 0x04000000);   /* near-invisible */

    /* Text lines */
    int line_h = 18;
    int visible = ch / line_h;
    if (visible > TERM_LINES) visible = TERM_LINES;

    for (int i = 0; i < visible; i++) {
        int ty = cy + 6 + i * line_h;
        /* Colour the [  OK  ] token differently */
        sys_gfx_text(cx + 8, ty, term_history[i], term_colors[i]);
        /* If it contains [  OK  ] re-draw that part in green */
        /* (simple: check last char position) */
    }

    /* Blinking cursor on last line */
    int blink_on = (tick / 30) % 2;
    if (blink_on) {
        int cur_y = cy + 6 + (visible - 1) * line_h;
        /* Find end of last string */
        int len = str_len(term_history[TERM_LINES - 1]);
        sys_gfx_rect_filled(cx + 8 + len * 8, cur_y, 8, 14, C_TERM_GREEN);
    }

    /* Scrollbar track */
    int sb_x = cx + cw - 8;
    sys_gfx_rect_filled(sb_x, cy, 6, ch, 0xFF1A1A2A);
    /* Thumb */
    int thumb_h = ch / 3;
    int thumb_y = cy + ch - thumb_h;
    sys_gfx_rect_rounded(sb_x, thumb_y, 6, thumb_h, 3, 0xFF444466);

    /* Status bar inside terminal */
    int sb_y = cy + ch - 18;
    sys_gfx_rect_filled(cx, sb_y, cw - 8, 16, 0xFF1A1A3A);
    sys_gfx_text(cx + 8, sb_y + 2, "bash  utf-8  LF  120x32", 0xFF666688);

    char tickbuf[16];
    itoa_simple(tick, tickbuf);
    sys_gfx_text(cx + cw - 80, sb_y + 2, "tick:", 0xFF666688);
    sys_gfx_text(cx + cw - 48, sb_y + 2, tickbuf, C_TERM_CYAN);
}

/* ------------------------------------------------------------------ */
/*  Desktop icons                                                      */
/* ------------------------------------------------------------------ */

typedef struct { int x, y; color_t bg; const char *label; } IconDef;

static const IconDef icons[] = {
    { ICON_COL1, ICON_ROW1, C_ICON_TERM,  "Terminal" },
    { ICON_COL1, ICON_ROW2, C_ICON_FILES, "Files"    },
    { ICON_COL1, ICON_ROW3, C_ICON_NET,   "Network"  },
    { ICON_COL2, ICON_ROW1, C_ICON_SYS,   "System"   },
    { ICON_COL2, ICON_ROW2, C_ICON_GAME,  "Games"    },
    { ICON_COL2, ICON_ROW3, C_ICON_SETT,  "Settings" },
};
#define NUM_ICONS 6

static void draw_desktop_icons(void) {
    for (int i = 0; i < NUM_ICONS; i++) {
        const IconDef *ic = &icons[i];
        int x = ic->x, y = ic->y;
        int s = ICON_SIZE;
        int r = s / 5;

        /* Shadow */
        sys_gfx_rect_rounded(x + 3, y + 3, s, s, r, 0x66000000);

        /* Body gradient */
        sys_gfx_gradient(x, y, s, s, ic->bg,
                         ic->bg | 0xFF606060);   /* lighter bottom */
        /* Outline */
        sys_gfx_rect_rounded(x, y, s, s, r, 0x88FFFFFF);

        /* Top gloss */
        sys_gfx_gradient(x + 2, y + 2, s - 4, s / 3,
                         0x44FFFFFF, 0x00FFFFFF);

        /* Letter */
        sys_gfx_text(x + s / 2 - 4, y + s / 2 - 8,
                     ic->label, C_WHITE);

        /* Label below */
        int llen = str_len(ic->label);
        int lx   = x + (s - llen * 8) / 2;
        if (lx < x) lx = x;
        sys_gfx_text(lx, y + s + 4, ic->label, C_WHITE);
    }
}

/* ------------------------------------------------------------------ */
/*  Notification pop-up                                                */
/* ------------------------------------------------------------------ */

static void draw_notification(int tick) {
    /* Show for the first 3 seconds */
    if (tick > 180) return;

    int nx = SW - 230, ny = TASKBAR_Y - 70;
    int nw = 220,       nh = 58;

    sys_gfx_rect_rounded(nx, ny, nw, nh, 6, C_NOTIF_BG);
    sys_gfx_rect_rounded(nx, ny, nw, nh, 6, C_NOTIF_BORDER);

    /* Left colour accent bar */
    sys_gfx_rect_filled(nx, ny + 8, 4, nh - 16, C_NOTIF_BORDER);

    sys_gfx_text(nx + 12, ny + 8,  "BabsonOS Desktop", C_NET_DOT_ON);
    sys_gfx_text(nx + 12, ny + 26, "System ready.  All", C_WHITE);
    sys_gfx_text(nx + 12, ny + 42, "services started.", 0xFFAAAAAA);
}

/* ------------------------------------------------------------------ */
/*  Arc + progress bar helpers (implementations)                       */
/* ------------------------------------------------------------------ */

static void sys_gfx_arc_draw(int cx, int cy, int r,
                              int s, int e, int thick, color_t color) {
    /* Use the existing syscall wrapper instead of raw inline asm */
    sys_gfx_arc(cx, cy, r, s, e, thick, color);
}

static void sys_gfx_progress_bar_draw(int x, int y, int w, int h,
                                       int pct,
                                       color_t bar, color_t bg) {
    /* We implement this in userland to avoid a new syscall             */
    /* bg track */
    sys_gfx_rect_rounded(x, y, w, h, h/2, bg);
    /* filled part */
    int fw = (w - 2) * pct / 100;
    if (fw > 0)
        sys_gfx_rect_rounded(x+1, y+1, fw, h-2, (h-2)/2, bar);
    /* border */
    sys_gfx_rect_rounded(x, y, w, h, h/2, C_WIN_BORDER);
}

/* ------------------------------------------------------------------ */
/*  Main                                                               */
/* ------------------------------------------------------------------ */

int main(void) {
    int tick = 0;

    /* Seed and build the star field once */
    init_stars();

    /* Initial full-screen draw */
    sys_gfx_fill_screen(C_SKY_TOP);

    for (;;) {

        /* ── 1. Wallpaper ── */
        draw_wallpaper(tick);

        /* ── 2. Desktop icons ── */
        draw_desktop_icons();

        /* ── 3. Window bodies + chrome ── */

        /* System Monitor */
        draw_window_chrome(WIN1_X, WIN1_Y, WIN1_W, WIN1_H,
                           "System Monitor");
        draw_window_sysmon(tick);

        /* Network */
        draw_window_chrome(WIN2_X, WIN2_Y, WIN2_W, WIN2_H,
                           "Network Diagnostics");
        draw_window_net(tick);

        /* Terminal */
        draw_window_chrome(WIN3_X, WIN3_Y, WIN3_W, WIN3_H,
                           "Terminal  –  bash");
        draw_window_terminal(tick);

        /* ── 4. Taskbar (drawn last, always on top) ── */
        draw_taskbar(tick);

        /* ── 5. Notification pop-up ── */
        draw_notification(tick);

        /* ── 6. Input / exit ── */
        if (sys_kbhit()) {
            char c;
            sys_read(0, &c, 1);
            if (c == 'q' || c == 27 /* ESC */) break;
        }

        /* ~60 fps delay */
        for (volatile int i = 0; i < 1500000; i++);
        sys_yield();

        tick++;
    }

    sys_clear();
    return 0;
}
