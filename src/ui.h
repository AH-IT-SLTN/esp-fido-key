#pragma once
#include <stdbool.h>
#include <stdint.h>

void ui_init(void);
// Feed the current touch state every poll cycle.
void ui_touch(bool down, uint16_t x, uint16_t y);
// Periodic housekeeping (timeouts, USB state changes, redraw).
void ui_tick(void);
