#pragma once
#include <stdbool.h>
#include <stdint.h>

// Turns accelerometer samples into "tilted up/right/down/left" selections.
// Tilt is measured relative to the pose the board was held in when
// tilt_reset() was called (slowly following the hand while it is held still),
// so it works lying flat on a desk as well as held at an angle (up to ~75 deg).
// Directions are in screen coordinates (rotation applied): the edge that goes
// down is the selected one, like a marble rolling there.
typedef enum { TILT_NONE = -1, TILT_UP = 0, TILT_RIGHT, TILT_DOWN, TILT_LEFT } tilt_dir_t;

void tilt_reset(void);
// Feed one sample (panel axes, from imu_read). Returns a direction once it has
// been held long enough; after that the board must go back to neutral first.
tilt_dir_t tilt_update(const float a[3], uint32_t dt_ms);

// Current tilt for drawing: -1..1 per axis, 1 = selection threshold.
void tilt_position(float *x, float *y);
// Direction currently being held (TILT_NONE if none) and progress 0..1.
tilt_dir_t tilt_holding(float *progress);
// True while the board has to go back to neutral before the next selection.
bool tilt_wait_neutral(void);
// Forget a selection in progress; the board must go back to neutral first.
void tilt_disarm(void);

// Shake detection: a few strong jolts within a short time.
// Returns true once per shake (then pauses for a moment).
bool shake_update(const float a[3], uint32_t dt_ms);
// Forget jolts so far (e.g. while the screen is touched: taps are not shakes).
void shake_reset(void);
// A jolt was seen recently: tilt readings are not trustworthy.
bool shake_active(void);
