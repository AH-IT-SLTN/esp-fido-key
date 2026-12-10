#include "tilt.h"

#include <math.h>
#include "gfx.h"

#define DEG        0.0174533f
#define NEUTRAL    (10 * DEG)  // back in the middle
#define SELECT     (22 * DEG)  // selecting a direction
#define MIN_UP_Z   0.25f       // screen must face up, at most ~75 deg from flat
#define DOMINANCE  1.4f    // main axis must beat the other one by this factor
#define HOLD_MS    200     // how long a direction must be held
#define FOLLOW_MS  1500.0f // time constant for following the hand while neutral
#define REF_SAMPLES 6      // samples averaged for the initial neutral pose

#define SHAKE_G       0.9f  // jolt: |a| differs from 1 g by more than this
#define SHAKE_RELEASE 0.4f  // ... and must come back below this before the next jolt
#define SHAKE_JOLTS   3     // jolts needed for a shake
#define SHAKE_GAP_MS  500   // max time between jolts
#define SHAKE_PAUSE_MS 1000 // no second shake right after one
#define SHAKE_QUIET_MS 400  // tilting ignored this long after a jolt

static float ref[3];           // neutral "up" direction (unit vector)
static float zsign = 1;        // -1 if the IMU is on the back of the board (z points into the screen)
static float ref_sum[3];
static int ref_n;
static bool armed;             // false: must return to neutral first
static tilt_dir_t held = TILT_NONE;
static uint32_t held_ms;
static float sx, sy;           // last tilt, screen coordinates

static float wrap(float a) {                  // to -pi..pi
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static bool normalize(float v[3]) {
    float n = sqrtf(dot(v, v));
    if (n < 1e-6f) return false;
    for (int i = 0; i < 3; i++) v[i] /= n;
    return true;
}

void tilt_reset(void) {
    ref_n = 0;
    ref_sum[0] = ref_sum[1] = ref_sum[2] = 0;
    armed = false;
    held = TILT_NONE;
    held_ms = 0;
    sx = sy = 0;
}

tilt_dir_t tilt_update(const float a[3], uint32_t dt_ms) {
    float v[3] = {a[0], a[1], a[2]};
    float g = sqrtf(dot(v, v));
    if (g < 0.6f || g > 1.4f || !normalize(v)) {   // shaken or free fall: ignore
        held = TILT_NONE;
        return TILT_NONE;
    }

    if (ref_n < REF_SAMPLES) {                      // learn the neutral pose
        for (int i = 0; i < 3; i++) ref_sum[i] += v[i];
        if (++ref_n == REF_SAMPLES) {
            for (int i = 0; i < 3; i++) ref[i] = ref_sum[i];
            if (!normalize(ref)) ref_n = 0;
            zsign = ref[2] < 0 ? -1.0f : 1.0f;
        }
        return TILT_NONE;
    }

    // Roll (around the panel's y axis) and pitch (around its x axis) relative
    // to the neutral pose. The up vector moves away from the edge that goes down.
    float vz = zsign * v[2], rz = zsign * ref[2];
    if (vz < MIN_UP_Z || rz < MIN_UP_Z) {          // held (almost) upright: no reliable angles
        held = TILT_NONE;
        return TILT_NONE;
    }
    float px = wrap(atan2f(-v[0], vz) - atan2f(-ref[0], rz));
    float py = wrap(atan2f(-v[1], vz) - atan2f(-ref[1], rz));
    gfx_map_vector(&px, &py);
    sx = px; sy = py;
    float mag = sqrtf(px * px + py * py);

    if (mag < NEUTRAL) {
        armed = true;
        held = TILT_NONE;
        float k = (float)dt_ms / FOLLOW_MS;         // follow slow hand drift
        if (k > 1) k = 1;
        for (int i = 0; i < 3; i++) ref[i] += (v[i] - ref[i]) * k;
        normalize(ref);
        return TILT_NONE;
    }
    if (!armed) return TILT_NONE;

    float ax = fabsf(px), ay = fabsf(py);
    tilt_dir_t dir = TILT_NONE;
    if (mag >= SELECT) {
        if (ax > ay * DOMINANCE) dir = px > 0 ? TILT_RIGHT : TILT_LEFT;
        else if (ay > ax * DOMINANCE) dir = py > 0 ? TILT_DOWN : TILT_UP;
    }
    if (dir == TILT_NONE) { held = TILT_NONE; return TILT_NONE; }
    if (dir != held) { held = dir; held_ms = 0; return TILT_NONE; }
    held_ms += dt_ms;
    if (held_ms < HOLD_MS) return TILT_NONE;
    held = TILT_NONE;
    armed = false;
    return dir;
}

void tilt_position(float *x, float *y) {
    *x = sx / SELECT;
    *y = sy / SELECT;
}

tilt_dir_t tilt_holding(float *progress) {
    if (progress) *progress = held == TILT_NONE ? 0 : fminf(1.0f, (float)held_ms / HOLD_MS);
    return held;
}

bool tilt_wait_neutral(void) { return !armed && ref_n >= REF_SAMPLES; }

void tilt_disarm(void) {
    armed = false;
    held = TILT_NONE;
}

static uint32_t since_jolt = 100000, pause_ms;
static int jolts;
static bool jolt_on;

bool shake_update(const float a[3], uint32_t dt_ms) {
    float dev = fabsf(sqrtf(dot(a, a)) - 1.0f);
    if (since_jolt < 100000) since_jolt += dt_ms;
    pause_ms = pause_ms > dt_ms ? pause_ms - dt_ms : 0;
    if (!jolt_on && dev > SHAKE_G) {
        jolt_on = true;
        if (since_jolt > SHAKE_GAP_MS) jolts = 0;
        jolts++;
        since_jolt = 0;
    } else if (jolt_on && dev < SHAKE_RELEASE) {
        jolt_on = false;
    }
    if (jolts >= SHAKE_JOLTS && pause_ms == 0) {
        jolts = 0;
        pause_ms = SHAKE_PAUSE_MS;
        return true;
    }
    if (jolts >= SHAKE_JOLTS) jolts = 0;       // shaken on during the pause: don't carry over
    return false;
}

void shake_reset(void) {
    jolts = 0;
    jolt_on = false;
}

bool shake_active(void) { return since_jolt < SHAKE_QUIET_MS; }
