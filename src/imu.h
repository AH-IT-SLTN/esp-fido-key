#pragma once
#include <stdbool.h>

// QMI8658 6-axis IMU on the shared I2C bus.
// Call after touch_init(), which sets up the I2C bus.
bool imu_init(void);
bool imu_present(void);

// Acceleration in g, x/y mapped to panel axes (x = right, y = down on the
// unrotated panel) using CFG_TILT_AXES; z as measured (its sign depends on the
// side of the board the chip is on, tilt.c handles that).
// At rest the vector points up (away from the earth).
// cw_dps (may be NULL): turn rate around the screen normal in deg/s,
// positive = clockwise as seen when looking at the screen.
bool imu_read(float a[3], float *cw_dps);
