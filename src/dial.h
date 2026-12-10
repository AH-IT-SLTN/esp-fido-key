#pragma once
#include <stdbool.h>
#include <stdint.h>

// Safe-dial PIN entry: turning the board in its own plane turns a ring of the
// digits 0..9. The digit under the fixed marker at the top is the selected one.
#define DIAL_STEP_DEG 36.0f            // ring angle per digit

// New random start position (on a digit).
void dial_reset(void);
// Feed every IMU sample, on every screen: it also learns the gyro offset
// while the board lies still, so the ring does not drift.
void dial_update(float cw_dps, const float a[3], uint32_t dt_ms);

float dial_angle(void);                // ring rotation, degrees clockwise
int   dial_digit(void);                // digit under the marker
bool  dial_moving(void);               // turning or still settling on a digit
