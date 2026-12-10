#include "gfx.h"
#include "display.h"

#include <stdbool.h>
#include <string.h>

static inline uint16_t swap(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

int gfx_w = LCD_WIDTH, gfx_h = LCD_HEIGHT;
static int s_rot;   // 0..3 = 0/90/180/270 degrees clockwise

void gfx_set_rotation(int degrees) {
    s_rot = ((degrees % 360 + 360) % 360) / 90;
    bool landscape = s_rot & 1;
    gfx_w = landscape ? LCD_HEIGHT : LCD_WIDTH;
    gfx_h = landscape ? LCD_WIDTH : LCD_HEIGHT;
}

void gfx_map_touch(uint16_t *x, uint16_t *y) {
    int tx = *x, ty = *y, lx, ly;
    switch (s_rot) {
    case 1:  lx = ty;                  ly = LCD_WIDTH - 1 - tx;  break;
    case 2:  lx = LCD_WIDTH - 1 - tx;  ly = LCD_HEIGHT - 1 - ty; break;
    case 3:  lx = LCD_HEIGHT - 1 - ty; ly = tx;                  break;
    default: lx = tx;                  ly = ty;                  break;
    }
    *x = (uint16_t)lx;
    *y = (uint16_t)ly;
}

void gfx_map_vector(float *x, float *y) {
    float tx = *x, ty = *y;
    switch (s_rot) {
    case 1:  *x = ty;  *y = -tx; break;
    case 2:  *x = -tx; *y = -ty; break;
    case 3:  *x = -ty; *y = tx;  break;
    default: break;
    }
}

// Logical rectangle (already clipped) -> panel framebuffer
static void raw_rect(int x, int y, int w, int h, uint16_t c_swapped) {
    int px0, py0, pw, ph;
    switch (s_rot) {
    case 1:  px0 = LCD_WIDTH - y - h; py0 = x;                  pw = h; ph = w; break;
    case 2:  px0 = LCD_WIDTH - x - w; py0 = LCD_HEIGHT - y - h; pw = w; ph = h; break;
    case 3:  px0 = y;                 py0 = LCD_HEIGHT - x - w; pw = h; ph = w; break;
    default: px0 = x;                 py0 = y;                  pw = w; ph = h; break;
    }
    for (int j = 0; j < ph; j++) {
        uint16_t *row = &display_fb[(py0 + j) * LCD_WIDTH + px0];
        for (int i = 0; i < pw; i++) row[i] = c_swapped;
    }
}

// Clip rectangle in screen coordinates (x0,y0 inclusive, x1,y1 exclusive)
static int s_cx0, s_cy0, s_cx1 = 1 << 15, s_cy1 = 1 << 15;

void gfx_set_clip(int x, int y, int w, int h) {
    s_cx0 = x; s_cy0 = y; s_cx1 = x + w; s_cy1 = y + h;
}

void gfx_reset_clip(void) {
    s_cx0 = s_cy0 = 0; s_cx1 = s_cy1 = 1 << 15;
}

static inline void px(int x, int y, uint16_t c_swapped) {
    if ((unsigned)x < (unsigned)gfx_w && (unsigned)y < (unsigned)gfx_h &&
        x >= s_cx0 && x < s_cx1 && y >= s_cy0 && y < s_cy1)
        raw_rect(x, y, 1, 1, c_swapped);
}

void gfx_clear(uint16_t color) {
    uint16_t c = swap(color);
    for (size_t i = 0; i < LCD_WIDTH * LCD_HEIGHT; i++) display_fb[i] = c;
}

void gfx_fill_rect(int x, int y, int w, int h, uint16_t color) {
    int x0 = s_cx0 > 0 ? s_cx0 : 0, y0 = s_cy0 > 0 ? s_cy0 : 0;
    int x1 = s_cx1 < gfx_w ? s_cx1 : gfx_w, y1 = s_cy1 < gfx_h ? s_cy1 : gfx_h;
    if (x < x0) { w -= x0 - x; x = x0; }
    if (y < y0) { h -= y0 - y; y = y0; }
    if (x + w > x1) w = x1 - x;
    if (y + h > y1) h = y1 - y;
    if (w <= 0 || h <= 0) return;
    raw_rect(x, y, w, h, swap(color));
}

void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint16_t color) {
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    gfx_fill_rect(x, y + r, w, h - 2 * r, color);
    for (int j = 0; j < r; j++) {
        // horizontal inset for this row of the corner
        int dy = r - j;
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r) dx++;
        int inset = r - dx;
        gfx_fill_rect(x + inset, y + j, w - 2 * inset, 1, color);
        gfx_fill_rect(x + inset, y + h - 1 - j, w - 2 * inset, 1, color);
    }
}

// Decode one UTF-8 sequence, return ASCII glyph index char ('?' if unsupported)
static char next_glyph(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (*s < 0x80) { (*p)++; return (char)*s; }
    int len = (*s >= 0xF0) ? 4 : (*s >= 0xE0) ? 3 : 2;
    for (int i = 0; i < len && s[i]; i++) (*p)++;
    return '?';
}

static void draw_glyph(int x, int y, char ch, const font_t *f, uint16_t fg_sw) {
    if (ch < 0x20 || ch > 0x7E) ch = '?';
    int bpr = (f->Width + 7) / 8;
    const uint8_t *g = f->table + (size_t)(ch - 0x20) * bpr * f->Height;
    for (int row = 0; row < f->Height; row++) {
        for (int col = 0; col < f->Width; col++) {
            if (g[row * bpr + col / 8] & (0x80 >> (col % 8))) px(x + col, y + row, fg_sw);
        }
    }
}

int gfx_text_width(const char *s, const font_t *f) {
    int n = 0;
    while (*s) { next_glyph(&s); n++; }
    return n * f->Width;
}

int gfx_text(int x, int y, const char *s, const font_t *f, uint16_t fg, int max_w) {
    uint16_t c = swap(fg);
    int total = gfx_text_width(s, f);
    int max_chars = max_w / f->Width;
    bool truncate = max_w > 0 && total > max_w;
    if (truncate) max_chars -= 1;   // room for ellipsis
    int n = 0;
    while (*s) {
        if (truncate && n >= max_chars) break;
        draw_glyph(x + n * f->Width, y, next_glyph(&s), f, c);
        n++;
    }
    if (truncate) {
        // ellipsis: three dots in the last cell
        int cx = x + n * f->Width;
        int dot = f->Height / 10 > 1 ? f->Height / 10 : 2;
        int by = y + f->Height * 3 / 4 - dot;
        for (int k = 0; k < 3; k++)
            gfx_fill_rect(cx + k * (f->Width / 3) + 1, by, dot, dot, fg);
        n++;
    }
    return n * f->Width;
}

void gfx_text_centered(int cx, int y, const char *s, const font_t *f, uint16_t fg, int max_w) {
    int w = gfx_text_width(s, f);
    if (max_w > 0 && w > max_w) w = max_w;
    gfx_text(cx - w / 2, y, s, f, fg, max_w);
}

uint16_t gfx_contrast(uint16_t bg) {
    int r = (bg >> 11) << 3, g = ((bg >> 5) & 0x3F) << 2, b = (bg & 0x1F) << 3;
    int lum = (r * 299 + g * 587 + b * 114) / 1000;
    return lum > 150 ? C_BLACK : C_WHITE;
}

uint16_t gfx_dim(uint16_t c) {
    int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
    return (uint16_t)(((r * 6 / 10) << 11) | ((g * 6 / 10) << 5) | (b * 6 / 10));
}

void gfx_char_scaled(int x, int y, char ch, const font_t *f, uint16_t fg, int scale) {
    if (ch < 0x20 || ch > 0x7E) ch = '?';
    int bpr = (f->Width + 7) / 8;
    const uint8_t *g = f->table + (size_t)(ch - 0x20) * bpr * f->Height;
    for (int row = 0; row < f->Height; row++) {
        for (int col = 0; col < f->Width; col++) {
            if (g[row * bpr + col / 8] & (0x80 >> (col % 8)))
                gfx_fill_rect(x + col * scale, y + row * scale, scale, scale, fg);
        }
    }
}
