#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board.h"

// Framebuffer in panel byte order (RGB565, big endian). Use gfx.h to draw.
extern uint16_t display_fb[LCD_WIDTH * LCD_HEIGHT];

void display_init(board_rev_t rev);
void display_set_brightness(uint8_t percent);   // 0..100
void display_flush(void);                       // push whole framebuffer
void display_power(bool on);                    // panel on/off (sleep)
