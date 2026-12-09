#include "eyes.h"

#include <math.h>
#include <string.h>
#include "display.h"
#include "gfx.h"
#include "pico/rand.h"

// Geometry (portrait 368 x 448)
#define EYE_Y      ((gfx_h * 45) / 100)
#define EYE_LX     (gfx_w / 2 - 82)
#define EYE_RX     (gfx_w / 2 + 82)
#define EYE_RXR    74      // sclera radius x
#define EYE_RYR    96      // sclera radius y
#define IRIS_R     40
#define PUPIL_R    21
#define SHINE_R    9
#define TRAVEL_X   (EYE_RXR - IRIS_R - 6)
#define TRAVEL_Y   (EYE_RYR - IRIS_R - 8)

#define C_SCLERA   RGB565(245, 245, 240)
#define C_IRIS     RGB565(56, 189, 248)
#define C_IRIS_IN  RGB565(14, 116, 144)
#define C_PUPIL    RGB565(10, 10, 14)
#define C_BROW     RGB565(200, 200, 210)

typedef enum { MOOD_NORMAL, MOOD_CROSS, MOOD_ROLL, MOOD_SLEEPY } mood_t;

static struct {
    float gx[2], gy[2];        // current gaze per eye, -1..1
    float tx, ty;              // wandering target
    uint32_t t;                // ms since reset
    uint32_t next_move, next_blink, mood_until;
    int32_t blink_t;           // ms into current blink, -1 = none
    bool double_blink;
    mood_t mood;
    bool touching;
    int fx, fy;                // finger position
    float brow;                // 0 = rest, 1 = raised (surprised)
    float lid;                 // resting lid closure (sleepy)
} e;

static uint32_t rnd(uint32_t lo, uint32_t hi) { return lo + get_rand_32() % (hi - lo + 1); }
static float frnd(void) { return (float)(get_rand_32() % 2001) / 1000.0f - 1.0f; }

void eyes_reset(void) {
    memset(&e, 0, sizeof e);
    e.blink_t = -1;
    e.next_move = 300;
    e.next_blink = rnd(1500, 4000);
}

static float approach(float v, float target, float k) { return v + (target - v) * k; }

bool eyes_update(uint32_t dt, bool touching, int tx, int ty) {
    e.t += dt;
    e.touching = touching;
    e.fx = tx; e.fy = ty;

    // --- mood ------------------------------------------------------------
    if (e.mood != MOOD_NORMAL && e.t > e.mood_until && e.mood != MOOD_SLEEPY) e.mood = MOOD_NORMAL;
    if (e.t > 45000 && e.mood == MOOD_NORMAL) e.mood = MOOD_SLEEPY;   // long idle
    if (touching && e.mood == MOOD_SLEEPY) e.mood = MOOD_NORMAL;      // woken up

    // --- where to look ---------------------------------------------------
    float target[2][2];
    if (touching) {
        // each eye looks at the finger on its own -> cross-eyed when close
        const int cx[2] = {EYE_LX, EYE_RX};
        for (int i = 0; i < 2; i++) {
            float vx = (float)(tx - cx[i]) / 140.0f, vy = (float)(ty - EYE_Y) / 140.0f;
            float len = sqrtf(vx * vx + vy * vy);
            if (len > 1.0f) { vx /= len; vy /= len; }
            target[i][0] = vx; target[i][1] = vy;
        }
    } else {
        if (e.t >= e.next_move) {
            uint32_t r = rnd(0, 99);
            if (e.mood == MOOD_NORMAL && r < 8) {
                e.mood = MOOD_CROSS; e.mood_until = e.t + 1400;
            } else if (e.mood == MOOD_NORMAL && r < 14) {
                e.mood = MOOD_ROLL; e.mood_until = e.t + 1600;
            }
            e.tx = frnd();
            e.ty = frnd() * 0.8f;
            if (rnd(0, 3) == 0) { e.tx = 0; e.ty = 0; }        // look at the user
            e.next_move = e.t + (e.mood == MOOD_SLEEPY ? rnd(2500, 5000) : rnd(700, 2600));
        }
        float gx = e.tx, gy = e.ty;
        if (e.mood == MOOD_ROLL) {                          // eye roll: circle upwards
            float a = (float)(e.mood_until - e.t) / 1600.0f * 6.2832f;
            gx = cosf(a); gy = -fabsf(sinf(a)) - 0.2f;
        }
        if (e.mood == MOOD_SLEEPY) gy = 0.5f;               // dozing, looking down
        target[0][0] = gx; target[0][1] = gy;
        target[1][0] = gx; target[1][1] = gy;
        if (e.mood == MOOD_CROSS) {
            target[0][0] = 0.95f;  target[0][1] = 0.1f;
            target[1][0] = -0.95f; target[1][1] = 0.1f;
        }
    }
    float k = touching ? 0.45f : (e.mood == MOOD_ROLL ? 0.5f : 0.22f);
    for (int i = 0; i < 2; i++) {
        e.gx[i] = approach(e.gx[i], target[i][0], k);
        e.gy[i] = approach(e.gy[i], target[i][1], k);
    }

    // --- blinking --------------------------------------------------------
    if (e.blink_t < 0 && e.t >= e.next_blink && !touching) {
        e.blink_t = 0;
        e.double_blink = rnd(0, 4) == 0;
    }
    if (e.blink_t >= 0) {
        e.blink_t += dt;
        if (e.blink_t > 170) {
            if (e.double_blink) { e.double_blink = false; e.blink_t = 0; }
            else {
                e.blink_t = -1;
                e.next_blink = e.t + (e.mood == MOOD_SLEEPY ? rnd(900, 2000) : rnd(1800, 5500));
            }
        }
    }
    e.brow = approach(e.brow, touching ? 1.0f : 0.0f, 0.35f);
    e.lid = approach(e.lid, e.mood == MOOD_SLEEPY ? 0.55f : 0.0f, 0.05f);
    return true;
}

// --- drawing -------------------------------------------------------------

// Horizontal extent of the (possibly closing) sclera at row y.
static bool sclera_span(int cx, float ry, int y, int *x0, int *x1) {
    float dy = (float)(y - EYE_Y);
    if (ry < 1.0f || fabsf(dy) > ry) return false;
    float hw = EYE_RXR * sqrtf(1.0f - (dy * dy) / (ry * ry));
    *x0 = cx - (int)hw;
    *x1 = cx + (int)hw;
    return true;
}

// Filled circle, clipped to the sclera shape.
static void disc(int cx_eye, float ry, int x, int y, int r, uint16_t c) {
    for (int dy = -r; dy <= r; dy++) {
        int sx0, sx1;
        if (!sclera_span(cx_eye, ry, y + dy, &sx0, &sx1)) continue;
        int hw = (int)sqrtf((float)(r * r - dy * dy));
        int a = x - hw, b = x + hw;
        if (a < sx0) a = sx0;
        if (b > sx1) b = sx1;
        if (b >= a) gfx_fill_rect(a, y + dy, b - a + 1, 1, c);
    }
}

static void draw_eye(int i, float closure) {
    int cx = i == 0 ? EYE_LX : EYE_RX;
    // eyelids close towards a line slightly below the centre
    float ry = EYE_RYR * (1.0f - closure);
    if (ry < 3.0f) {
        gfx_fill_round_rect(cx - EYE_RXR + 6, EYE_Y + 6, 2 * EYE_RXR - 12, 6, 3, C_SCLERA);
        return;
    }
    for (int y = EYE_Y - (int)ry; y <= EYE_Y + (int)ry; y++) {
        int x0, x1;
        if (sclera_span(cx, ry, y, &x0, &x1)) gfx_fill_rect(x0, y, x1 - x0 + 1, 1, C_SCLERA);
    }
    int px = cx + (int)(e.gx[i] * TRAVEL_X);
    int py = EYE_Y + (int)(e.gy[i] * TRAVEL_Y);
    int pr = e.touching ? PUPIL_R + 5 : PUPIL_R;          // excited: big pupils
    disc(cx, ry, px, py, IRIS_R, C_IRIS);
    disc(cx, ry, px, py, IRIS_R - 9, C_IRIS_IN);
    disc(cx, ry, px, py, pr, C_PUPIL);
    disc(cx, ry, px - 12, py - 13, SHINE_R, C_WHITE);
    disc(cx, ry, px + 9, py + 10, 4, C_WHITE);
}

void eyes_draw(void) {
    gfx_clear(C_BLACK);

    float closure = e.lid;
    if (e.blink_t >= 0) {
        float p = (float)e.blink_t / 170.0f;               // 0..1
        float b = p < 0.5f ? p * 2.0f : (1.0f - p) * 2.0f;
        if (b > closure) closure = b;
    }
    if (e.touching) closure = 0.0f;
    draw_eye(0, closure);
    draw_eye(1, closure);

    // eyebrows pop up when surprised
    if (e.brow > 0.05f) {
        int lift = (int)(e.brow * 34.0f);
        int y = EYE_Y - EYE_RYR - 14 - lift;
        gfx_fill_round_rect(EYE_LX - 46, y, 92, 14, 7, C_BROW);
        gfx_fill_round_rect(EYE_RX - 46, y, 92, 14, 7, C_BROW);
    }

    if (e.mood == MOOD_SLEEPY && !e.touching) {
        // floating "z Z"
        int ph = (int)(e.t / 40 % 60);
        gfx_text(gfx_w - 68 + ph / 6, 70 - ph / 2, "z", &Font20, C_GREY, 0);
        gfx_text(gfx_w - 50 + ph / 5, 40 - ph / 3, "Z", &Font24, C_GREY, 0);
    }

    // hint
    if ((e.t / 1200) % 2 == 0 || e.touching)
        gfx_text_centered(gfx_w / 2, gfx_h - 52,
                          e.touching ? "Hello!" : "touch me", &Font20, C_GREY, 0);
}
