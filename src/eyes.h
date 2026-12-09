#pragma once
#include <stdbool.h>
#include <stdint.h>

// Idle "screensaver": two cartoon eyes that look around, blink, sometimes go
// cross-eyed or get sleepy, and stare at your finger when you touch them.
void eyes_reset(void);
// Advance the animation. touching/tx/ty = current finger, if any.
// Returns true if the picture changed and should be redrawn.
bool eyes_update(uint32_t dt_ms, bool touching, int tx, int ty);
void eyes_draw(void);   // draws the full screen into the framebuffer
