#include "dial.h"

#include <math.h>
#include "pico/rand.h"

#define GAIN         2.0f     // ring turns this much faster than the board (18 deg per digit)
#define DEADBAND_DPS 2.0f     // slower turning is ignored (gyro noise / offset rest)
#define STILL_DPS    4.0f     // "lying still" for learning the gyro offset ...
#define STILL_G      0.06f    // ... and no acceleration apart from gravity
#define STILL_MS     300      // ... for this long
#define SNAP_AFTER_MS 120     // not turned for this long: settle on the nearest digit
#define SNAP_MS      90.0f    // settle time constant

static float angle;           // ring angle, degrees clockwise
static float bias;            // gyro offset, deg/s
static bool bias_known;
static uint32_t still_ms, calm_ms;
static bool turning;

void dial_reset(void) {
    angle = (float)(get_rand_32() % 10) * DIAL_STEP_DEG;
    calm_ms = SNAP_AFTER_MS;
    turning = false;
}

void dial_update(float cw_dps, const float a[3], uint32_t dt_ms) {
    float dt = (float)dt_ms / 1000.0f;

    // learn the gyro offset while the board lies still
    float g = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    float limit = bias_known ? STILL_DPS : 15.0f;
    if (fabsf(cw_dps - bias) < limit && fabsf(g - 1.0f) < STILL_G) {
        if (still_ms < 100000) still_ms += dt_ms;
    } else {
        still_ms = 0;
    }
    if (still_ms > STILL_MS) {
        float k = dt / (bias_known ? 2.0f : 0.2f);
        if (k > 1) k = 1;
        bias += (cw_dps - bias) * k;
        if (still_ms > 2 * STILL_MS) bias_known = true;
    }

    float rate = cw_dps - bias;
    if (fabsf(rate) < DEADBAND_DPS) rate = 0;
    turning = rate != 0;
    angle += GAIN * rate * dt;
    angle = fmodf(angle, 360.0f);
    if (angle < 0) angle += 360.0f;

    // settle on the nearest digit when the board is not turned
    if (turning) {
        calm_ms = 0;
    } else if ((calm_ms += dt_ms) >= SNAP_AFTER_MS) {
        float target = roundf(angle / DIAL_STEP_DEG) * DIAL_STEP_DEG;
        float k = dt * 1000.0f / SNAP_MS;
        if (k > 1) k = 1;
        angle += (target - angle) * k;
        if (fabsf(target - angle) < 0.05f) angle = target;
    }
}

float dial_angle(void) { return angle; }

int dial_digit(void) {
    // digit i sits at angle + i * step (clockwise from the top)
    int i = (int)lroundf(-angle / DIAL_STEP_DEG);
    return ((i % 10) + 10) % 10;
}

bool dial_moving(void) {
    float target = roundf(angle / DIAL_STEP_DEG) * DIAL_STEP_DEG;
    return turning || fabsf(target - angle) > 0.05f;
}
