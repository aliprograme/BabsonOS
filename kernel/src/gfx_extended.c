/*
 * gfx_extended.c  –  BabsonOS Extended Graphics primitives
 *
 * Compile alongside gfx.c.  All routines are pure software-rasterised
 * and work directly on top of fb_putpixel / gfx_draw_pixel.
 *
 * Includes:
 *   • Filled / outline triangle   (scanline algorithm)
 *   • Filled / outline ellipse    (midpoint algorithm)
 *   • Arc / sector                (integer trig via LUT)
 *   • Arbitrary polygon           (outline + scanline fill)
 *   • Drop-shadow rect helper
 *   • Alpha-blend pixel
 *   • Fast hline / vline
 *   • Progress bar widget
 *   • Desktop icon widget
 */

#include "gfx.h"
#include "framebuffer.h"   /* fb_putpixel, fb_get_width, fb_get_height */
#include "util.h"          /* memset, ABS etc. */
#include "stdio.h"         /* printf (debug only) */

/* ------------------------------------------------------------------ */
/*  Internal helpers                                                    */
/* ------------------------------------------------------------------ */

#define GFX_ABS(x)       ((x) < 0 ? -(x) : (x))
#define GFX_MIN(a,b)     ((a) < (b) ? (a) : (b))
#define GFX_MAX(a,b)     ((a) > (b) ? (a) : (b))
#define GFX_CLAMP(v,lo,hi) GFX_MIN(GFX_MAX(v,lo),hi)
#define GFX_SWAP_INT(a,b) do { int _t=(a);(a)=(b);(b)=_t; } while(0)

/* Very small fixed-point sin/cos look-up table (degrees 0-90, Q8.8) */
/* sin_lut[d] = (int)(sin(d*PI/180) * 256)  for d = 0..90             */
static const int sin_lut[91] = {
    0,   4,   9,  13,  18,  22,  27,  31,  36,  40,
   44,  49,  53,  57,  62,  66,  70,  74,  79,  83,
   87,  91,  95,  99, 103, 107, 111, 115, 119, 122,
  126, 130, 133, 137, 140, 144, 147, 150, 154, 157,
  160, 163, 166, 169, 172, 175, 177, 180, 183, 185,
  188, 190, 192, 195, 197, 199, 201, 203, 205, 207,
  208, 210, 212, 213, 215, 216, 218, 219, 220, 221,
  222, 223, 224, 225, 226, 227, 228, 228, 229, 229,
  230, 230, 231, 231, 231, 232, 232, 232, 232, 232,
  232
};

static int gfx_cos_deg(int d) {
    d = ((d % 360) + 360) % 360;
    if (d <= 90)  return  sin_lut[90 - d];
    if (d <= 180) return -sin_lut[d - 90];
    if (d <= 270) return -sin_lut[270 - d];
    return  sin_lut[d - 270];
}
static int gfx_sin_deg(int d) {
    d = ((d % 360) + 360) % 360;
    if (d <= 90)  return  sin_lut[d];
    if (d <= 180) return  sin_lut[180 - d];
    if (d <= 270) return -sin_lut[d - 180];
    return -sin_lut[360 - d];
}

/* ------------------------------------------------------------------ */
/*  Fast horizontal / vertical lines                                   */
/* ------------------------------------------------------------------ */

void gfx_draw_hline(int x, int y, int len, color_t color) {
    for (int i = 0; i < len; i++) fb_putpixel(x + i, y, color);
}

void gfx_draw_vline(int x, int y, int len, color_t color) {
    for (int i = 0; i < len; i++) fb_putpixel(x, y + i, color);
}

/* ------------------------------------------------------------------ */
/*  Fill screen                                                        */
/* ------------------------------------------------------------------ */

void gfx_fill_screen(color_t color) {
    int w = fb_get_width();
    int h = fb_get_height();
    for (int j = 0; j < h; j++)
        gfx_draw_hline(0, j, w, color);
}

/* ------------------------------------------------------------------ */
/*  Alpha-blend pixel                                                  */
/*  Blends `src` over whatever is in the framebuffer at (x,y).        */
/*  alpha=255 → fully opaque src, alpha=0 → fully transparent.        */
/*  NOTE: requires fb_getpixel() — add a stub if missing.             */
/* ------------------------------------------------------------------ */

void gfx_blend_pixel(int x, int y, color_t src, uint8_t alpha) {
    if (alpha == 255) { fb_putpixel(x, y, src); return; }
    if (alpha == 0)   return;

    /* If fb_getpixel is not available, fall back to opaque draw */
#ifdef FB_HAS_GETPIXEL
    color_t dst = fb_getpixel(x, y);
    uint8_t sr = (src >> 16) & 0xFF, sg = (src >> 8) & 0xFF, sb = src & 0xFF;
    uint8_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    uint8_t a  = alpha;
    uint8_t nr = (sr * a + dr * (255 - a)) / 255;
    uint8_t ng = (sg * a + dg * (255 - a)) / 255;
    uint8_t nb = (sb * a + db * (255 - a)) / 255;
    fb_putpixel(x, y, (0xFF << 24) | (nr << 16) | (ng << 8) | nb);
#else
    fb_putpixel(x, y, (src & 0x00FFFFFF) | ((uint32_t)alpha << 24));
#endif
}

/* ------------------------------------------------------------------ */
/*  Triangles                                                          */
/* ------------------------------------------------------------------ */

/* Outline triangle – three lines */
void gfx_draw_triangle(int x0, int y0,
                        int x1, int y1,
                        int x2, int y2, color_t color) {
    gfx_draw_line(x0, y0, x1, y1, color);
    gfx_draw_line(x1, y1, x2, y2, color);
    gfx_draw_line(x2, y2, x0, y0, color);
}

/*
 * Filled triangle – flat-top / flat-bottom scanline decomposition.
 * Sort vertices by Y first (v0.y <= v1.y <= v2.y).
 */
void gfx_draw_triangle_filled(int x0, int y0,
                               int x1, int y1,
                               int x2, int y2, color_t color) {
    /* Sort by y */
    if (y0 > y1) { GFX_SWAP_INT(x0,x1); GFX_SWAP_INT(y0,y1); }
    if (y0 > y2) { GFX_SWAP_INT(x0,x2); GFX_SWAP_INT(y0,y2); }
    if (y1 > y2) { GFX_SWAP_INT(x1,x2); GFX_SWAP_INT(y1,y2); }

    int total_h = y2 - y0;
    if (total_h == 0) return;

    for (int y = y0; y <= y2; y++) {
        int second_half = (y >= y1 || y1 == y0);
        int seg_h = second_half ? (y2 - y1) : (y1 - y0);
        if (seg_h == 0) seg_h = 1;

        /* Interpolate along the long edge (v0→v2) and short edge */
        int xa = x0 + (int)((long)(x2 - x0) * (y - y0) / total_h);
        int xb;
        if (second_half)
            xb = x1 + (int)((long)(x2 - x1) * (y - y1) / seg_h);
        else
            xb = x0 + (int)((long)(x1 - x0) * (y - y0) / seg_h);

        if (xa > xb) GFX_SWAP_INT(xa, xb);
        gfx_draw_hline(xa, y, xb - xa + 1, color);
    }
}

/* ------------------------------------------------------------------ */
/*  Ellipse                                                            */
/* ------------------------------------------------------------------ */

/* Midpoint ellipse – outline */
void gfx_draw_ellipse(int cx, int cy, int rx, int ry, color_t color) {
    long rx2 = (long)rx * rx, ry2 = (long)ry * ry;
    long two_rx2 = 2 * rx2, two_ry2 = 2 * ry2;
    long x = 0, y = ry;
    long px = 0, py = two_rx2 * y;
    long p = (long)(ry2 - rx2 * ry + 0.25 * rx2);   /* ≈ integer */

    /* Region 1 */
    while (px < py) {
        fb_putpixel(cx + x, cy + y, color);
        fb_putpixel(cx - x, cy + y, color);
        fb_putpixel(cx + x, cy - y, color);
        fb_putpixel(cx - x, cy - y, color);
        x++;
        px += two_ry2;
        if (p < 0) {
            p += ry2 + px;
        } else {
            y--;
            py -= two_rx2;
            p += ry2 + px - py;
        }
    }

    /* Region 2 */
    p = (long)(ry2 * (x + 0.5) * (x + 0.5) +
               rx2 * (y - 1) * (y - 1) - rx2 * ry2);
    while (y >= 0) {
        fb_putpixel(cx + x, cy + y, color);
        fb_putpixel(cx - x, cy + y, color);
        fb_putpixel(cx + x, cy - y, color);
        fb_putpixel(cx - x, cy - y, color);
        y--;
        py -= two_rx2;
        if (p > 0) {
            p += rx2 - py;
        } else {
            x++;
            px += two_ry2;
            p += rx2 - py + px;
        }
    }
}

/* Filled ellipse – scanline per row */
void gfx_draw_ellipse_filled(int cx, int cy, int rx, int ry, color_t color) {
    if (rx == 0 || ry == 0) return;
    long rx2 = (long)rx * rx, ry2 = (long)ry * ry;
    for (int y = -ry; y <= ry; y++) {
        /* x^2/rx^2 + y^2/ry^2 <= 1  =>  x <= rx*sqrt(1 - y^2/ry^2) */
        long t  = ry2 - (long)y * y;
        if (t < 0) continue;
        /* integer sqrt via Newton (fast for small values) */
        long xs = rx2 * t / ry2;
        /* integer isqrt of xs */
        long s = xs;
        if (s == 0) continue;
        long r = s;
        for (int iter = 0; iter < 20; iter++) {
            long rn = (r + s / r) / 2;
            if (rn >= r) break;
            r = rn;
        }
        gfx_draw_hline(cx - (int)r, cy + y, 2 * (int)r + 1, color);
    }
}

/* ------------------------------------------------------------------ */
/*  Arc  (thick arc, integer degrees)                                  */
/* ------------------------------------------------------------------ */

void gfx_draw_arc(int cx, int cy, int r,
                  int start_deg, int end_deg,
                  int thickness, color_t color) {
    if (thickness < 1) thickness = 1;
    /* Walk degrees, draw filled circles at each point for thickness */
    int step = 1;
    for (int d = start_deg; d <= end_deg; d += step) {
        int px = cx + (r * gfx_cos_deg(d)) / 256;
        int py = cy - (r * gfx_sin_deg(d)) / 256;
        if (thickness == 1) {
            fb_putpixel(px, py, color);
        } else {
            int half = thickness / 2;
            gfx_draw_circle_filled(px, py, half, color);
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Polygon (arbitrary N vertices, stored as x0,y0,x1,y1,...)         */
/* ------------------------------------------------------------------ */

/* Outline */
void gfx_draw_polygon(const int *pts, int n, color_t color) {
    if (n < 2) return;
    for (int i = 0; i < n - 1; i++)
        gfx_draw_line(pts[2*i], pts[2*i+1], pts[2*i+2], pts[2*i+3], color);
    /* Close */
    gfx_draw_line(pts[2*(n-1)], pts[2*(n-1)+1], pts[0], pts[1], color);
}

/*
 * Scanline fill for a convex polygon (also works for simple concave).
 * Uses edge-crossing rule (ray casting per scanline).
 * Maximum 16 vertices to keep it stack-friendly.
 */
#define POLY_MAX_VERTS 32

void gfx_draw_polygon_filled(const int *pts, int n, color_t color) {
    if (n < 3 || n > POLY_MAX_VERTS) return;

    /* Find bounding box */
    int ymin = pts[1], ymax = pts[1];
    for (int i = 1; i < n; i++) {
        if (pts[2*i+1] < ymin) ymin = pts[2*i+1];
        if (pts[2*i+1] > ymax) ymax = pts[2*i+1];
    }

    for (int y = ymin; y <= ymax; y++) {
        /* Find intersections with each edge */
        int intersections[POLY_MAX_VERTS];
        int cnt = 0;

        for (int i = 0; i < n; i++) {
            int j   = (i + 1) % n;
            int y0  = pts[2*i+1], y1 = pts[2*j+1];
            int x0  = pts[2*i],   x1 = pts[2*j];

            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) {
                /* x at this scanline */
                int ix = x0 + (int)((long)(x1 - x0) * (y - y0) / (y1 - y0));
                intersections[cnt++] = ix;
            }
        }

        /* Sort intersections (insertion sort – cnt is small) */
        for (int a = 1; a < cnt; a++) {
            int v = intersections[a], b = a - 1;
            while (b >= 0 && intersections[b] > v) {
                intersections[b+1] = intersections[b]; b--;
            }
            intersections[b+1] = v;
        }

        /* Fill spans */
        for (int k = 0; k + 1 < cnt; k += 2)
            gfx_draw_hline(intersections[k], y,
                           intersections[k+1] - intersections[k] + 1, color);
    }
}

/* ------------------------------------------------------------------ */
/*  Drop-shadow rectangle                                              */
/*  Draws a blurred (stepped) shadow then a solid foreground rect.    */
/* ------------------------------------------------------------------ */

void gfx_draw_shadow_rect(int x, int y, int w, int h,
                           int shadow_off, color_t shadow_color) {
    /* Layered shadow: 3 increasingly lighter passes */
    for (int s = shadow_off; s > 0; s--) {
        uint8_t a = (uint8_t)(60 - s * 12);
        color_t sc = (shadow_color & 0x00FFFFFF) | ((uint32_t)a << 24);
        gfx_draw_rect_filled(x + s, y + s, w, h, sc);
    }
}

/* ------------------------------------------------------------------ */
/*  Progress bar widget                                                */
/* ------------------------------------------------------------------ */

void gfx_draw_progress_bar(int x, int y, int w, int h,
                            int percent,
                            color_t bar_color,
                            color_t bg_color) {
    percent = GFX_CLAMP(percent, 0, 100);

    /* Background track */
    gfx_draw_rect_rounded(x, y, w, h, h / 2, bg_color);

    /* Filled portion */
    int filled = (w - 2) * percent / 100;
    if (filled > 0) {
        gfx_draw_rect_rounded(x + 1, y + 1, filled, h - 2, (h - 2) / 2, bar_color);
    }

    /* Outline */
    gfx_draw_rect_rounded(x, y, w, h, h / 2, GFX_GREY);
}

/* ------------------------------------------------------------------ */
/*  Desktop icon widget                                                */
/*  Draws a rounded-rect icon with a letter/symbol and a label below. */
/* ------------------------------------------------------------------ */

void gfx_draw_icon(int x, int y, int size,
                   color_t bg, color_t fg,
                   const char *label) {
    int r = size / 5;

    /* Shadow */
    gfx_draw_shadow_rect(x, y, size, size, 3, GFX_BLACK);

    /* Body */
    gfx_draw_rect_rounded(x, y, size, size, r, bg);

    /* Border highlight */
    gfx_draw_rect_rounded(x, y, size, size, r, GFX_WHITE);

    /* Inner shine (top gloss) */
    gfx_draw_gradient_vertical(x + 2, y + 2, size - 4, size / 3,
                               (0xFFFFFFFF), bg);

    /* First character of label as icon symbol */
    if (label && label[0]) {
        int tx = x + size / 2 - 4;
        int ty = y + size / 2 - 8;
        fb_putc(tx, ty, label[0], fg);
    }

    /* Label text below the icon */
    if (label) {
        /* Centre the string (8 px per char) */
        int len = 0;
        const char *p = label; while (*p++) len++;
        int tx = x + (size - len * 8) / 2;
        if (tx < x) tx = x;
        gfx_draw_text(tx, y + size + 4, label, GFX_WHITE);
    }
}
