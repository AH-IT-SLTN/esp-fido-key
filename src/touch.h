#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board.h"

// Initialise the I2C bus, reset the touch controller and detect which one is
// fitted. Returns the board revision (V1 = FT3168, V2 = CST820).
// `forced` = 0 autodetects, 1/2 forces a revision.
board_rev_t touch_init(int forced);

// Returns true while a finger is down; x/y in display pixels.
bool touch_read(uint16_t *x, uint16_t *y);
