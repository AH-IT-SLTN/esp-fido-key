#pragma once
#include <stdbool.h>
#include <stdint.h>

// PIN entry with one rolling digit wheel per PIN digit.
#define SLOT_MAX_REELS 12

void slot_init(int reels);                         // all wheels to 0
void slot_layout(int x, int y, int w, int h);      // area for the wheels
bool slot_hit(int x, int y);                       // point on a wheel?

// Finger input: press on a wheel, moves, then release (down = false)
void slot_touch(bool down, int x, int y);

bool slot_update(uint32_t dt_ms);                  // physics; true while moving
bool slot_moving(void);
void slot_draw(uint16_t band_color);               // colour of the selection band

int  slot_get_pin(char *out);                      // writes digits + NUL, returns count
