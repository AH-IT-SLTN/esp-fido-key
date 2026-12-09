#pragma once
#include <stdint.h>

// Bitmap font: glyphs for ASCII 0x20..0x7E, row-major, MSB first,
// each row padded to whole bytes.
typedef struct {
    const uint8_t *table;
    uint16_t Width;
    uint16_t Height;
} font_t;

extern const font_t Font20;
extern const font_t Font24;
