#pragma once
#include <stdint.h>
#include "fonts.h"

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

#define C_BLACK   RGB565(0, 0, 0)
#define C_WHITE   RGB565(255, 255, 255)
#define C_GREY    RGB565(120, 120, 130)
#define C_DARK    RGB565(28, 28, 34)
#define C_PANEL   RGB565(44, 44, 54)
#define C_GREEN   RGB565(34, 197, 94)
#define C_RED     RGB565(239, 68, 68)
#define C_ACCENT  RGB565(59, 130, 246)

// Logical screen size after rotation (portrait 368x448, landscape 448x368)
extern int gfx_w, gfx_h;

// Rotate all drawing by 0, 90, 180 or 270 degrees (clockwise).
void gfx_set_rotation(int degrees);
// Convert a raw touch point (panel coordinates) to screen coordinates.
void gfx_map_touch(uint16_t *x, uint16_t *y);
// Same for a direction vector in panel axes (e.g. tilt).
void gfx_map_vector(float *x, float *y);

void gfx_clear(uint16_t color);
// Restrict all drawing to a rectangle (until gfx_reset_clip)
void gfx_set_clip(int x, int y, int w, int h);
void gfx_reset_clip(void);
// One character, each font pixel drawn as scale x scale block
void gfx_char_scaled(int x, int y, char ch, const font_t *f, uint16_t fg, int scale);
void gfx_fill_rect(int x, int y, int w, int h, uint16_t color);
void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint16_t color);
// Draw text (UTF-8; non-ASCII drawn as '?'), clipped to max_w pixels
// (ellipsis when truncated). Returns drawn width.
int  gfx_text(int x, int y, const char *s, const font_t *f, uint16_t fg, int max_w);
int  gfx_text_width(const char *s, const font_t *f);
void gfx_text_centered(int cx, int y, const char *s, const font_t *f, uint16_t fg, int max_w);
// Choose black or white for text on a given background
uint16_t gfx_contrast(uint16_t bg);
uint16_t gfx_dim(uint16_t c);   // darker variant for "pressed"
