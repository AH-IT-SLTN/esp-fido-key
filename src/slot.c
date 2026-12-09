#include "slot.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "fonts.h"

typedef enum { R_IDLE, R_DRAG, R_FREE, R_SNAP } wheel_mode_t;

typedef struct {
    float pos;          // continuous position in digits (unbounded)
    float vel;          // digits per second
    float target;       // for R_SNAP
    wheel_mode_t mode;
} wheel_t;

static wheel_t r[SLOT_MAX_REELS];
static int n;
static int bx, by, bw, bh;          // area
static int rw, gap, pitch, scale, x0;
// drag state
static int drag = -1;
static int drag_y0;
static float drag_pos0, last_pos;
static bool dragged;
static uint32_t since_move_ms;

static int mod10(int v) { return ((v % 10) + 10) % 10; }

void slot_init(int reels) {
    n = reels < 1 ? 1 : reels > SLOT_MAX_REELS ? SLOT_MAX_REELS : reels;
    memset(r, 0, sizeof r);
    drag = -1;
}

void slot_layout(int x, int y, int w, int h) {
    bx = x; by = y; bw = w; bh = h;
    gap = 8;
    rw = (w - (n - 1) * gap) / n;
    if (rw > 64) rw = 64;
    pitch = h / 3;                                 // three digits visible
    scale = 1;
    if (rw >= 40 && pitch >= 56) scale = 2;
    x0 = x + (w - (n * rw + (n - 1) * gap)) / 2;
}

static int wheel_at(int x, int y) {
    if (y < by || y >= by + bh) return -1;
    for (int i = 0; i < n; i++) {
        int rx = x0 + i * (rw + gap);
        if (x >= rx - gap / 2 && x < rx + rw + gap / 2) return i;
    }
    return -1;
}

bool slot_hit(int x, int y) { return wheel_at(x, y) >= 0; }

static void snap(wheel_t *e, float target) {
    e->target = target;
    e->mode = R_SNAP;
}

void slot_touch(bool down, int x, int y) {
    if (down) {
        if (drag < 0) {                            // press
            drag = wheel_at(x, y);
            if (drag < 0) return;
            wheel_t *e = &r[drag];
            e->mode = R_DRAG;
            e->vel = 0;
            drag_y0 = y;
            drag_pos0 = last_pos = e->pos;
            dragged = false;
            since_move_ms = 0;
            return;
        }
        wheel_t *e = &r[drag];
        if (abs(y - drag_y0) > 8) dragged = true;
        float p = drag_pos0 - (float)(y - drag_y0) / (float)pitch;
        if (p != e->pos) since_move_ms = 0;
        e->pos = p;
        return;
    }
    if (drag < 0) return;                          // release
    wheel_t *e = &r[drag];
    if (!dragged) {
        // tap above the band = previous digit, otherwise next digit
        float step = (drag_y0 < by + pitch) ? -1.0f : 1.0f;
        snap(e, roundf(e->pos) + step);
    } else if (since_move_ms > 80 || fabsf(e->vel) < 3.0f) {
        snap(e, roundf(e->pos));
    } else {
        e->mode = R_FREE;                          // flick: keep rolling
    }
    drag = -1;
}

bool slot_update(uint32_t dt_ms) {
    float dt = (float)dt_ms / 1000.0f;
    if (dt <= 0) return slot_moving();
    since_move_ms += dt_ms;
    for (int i = 0; i < n; i++) {
        wheel_t *e = &r[i];
        switch (e->mode) {
        case R_DRAG: {
            float v = (e->pos - last_pos) / dt;
            e->vel = e->vel * 0.5f + v * 0.5f;
            last_pos = e->pos;
            break;
        }
        case R_FREE:
            e->pos += e->vel * dt;
            e->vel *= expf(-3.0f * dt);
            if (fabsf(e->vel) < 4.0f)
                snap(e, e->vel > 0 ? ceilf(e->pos) : floorf(e->pos));
            break;
        case R_SNAP:
            e->pos += (e->target - e->pos) * (1.0f - expf(-16.0f * dt));
            if (fabsf(e->target - e->pos) < 0.01f) {
                e->pos = (float)mod10((int)lroundf(e->target));
                e->mode = R_IDLE;
            }
            break;
        case R_IDLE:
            break;
        }
    }
    return slot_moving();
}

bool slot_moving(void) {
    for (int i = 0; i < n; i++)
        if (r[i].mode != R_IDLE) return true;
    return false;
}

int slot_get_pin(char *out) {
    for (int i = 0; i < n; i++) out[i] = (char)('0' + mod10((int)lroundf(r[i].pos)));
    out[n] = 0;
    return n;
}

// --- drawing ---------------------------------------------------------------

static uint16_t grey(int v) { return RGB565(v, v, v + 8 > 255 ? 255 : v + 8); }

static void draw_wheel(int i, uint16_t band) {
    wheel_t *e = &r[i];
    int rx = x0 + i * (rw + gap);
    int cy = by + bh / 2;

    gfx_fill_round_rect(rx, by, rw, bh, 12, RGB565(30, 30, 36));
    gfx_fill_round_rect(rx + 3, cy - pitch / 2, rw - 6, pitch, 9, band);   // selection
    gfx_set_clip(rx, by + 4, rw, bh - 8);
    const font_t *f = &Font24;
    int gw = f->Width * scale, gh = f->Height * scale;
    float base = floorf(e->pos), frac = e->pos - base;
    for (int k = -2; k <= 2; k++) {
        int d = mod10((int)base + k);
        int yc = cy + (int)(((float)k - frac) * (float)pitch);
        // fade with distance from the centre
        float t = fminf(fabsf((float)(yc - cy)) / (float)pitch, 1.5f);
        int lvl = (int)(245 - 150 * fminf(t, 1.0f));
        gfx_char_scaled(rx + (rw - gw) / 2, yc - gh / 2, (char)('0' + d), f, grey(lvl), scale);
    }
    gfx_reset_clip();
}

void slot_draw(uint16_t band_color) {
    for (int i = 0; i < n; i++) draw_wheel(i, band_color);
}
