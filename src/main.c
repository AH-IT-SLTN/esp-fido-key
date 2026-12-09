// Touch Typer - firmware for the Waveshare RP2350-Touch-AMOLED-1.8.
// Shows subjects on the touchscreen; tapping an entry types its text
// as a USB keyboard.
#include <stdio.h>
#include "pico/stdlib.h"

#include "display.h"
#include "gfx.h"
#include "keyboard.h"
#include "touch.h"
#include "ui.h"
#include "macros_config.h"

#ifndef BOARD_VERSION
#define BOARD_VERSION 0
#endif

#define TOUCH_POLL_MS 15

int main(void) {
    stdio_init_all();

    board_rev_t rev = touch_init(BOARD_VERSION);
    display_init(rev);
    gfx_set_rotation(CFG_ROTATION);

    // Start USB after the (slow) panel init so enumeration is serviced promptly
    keyboard_init(CFG_LANG, CFG_SWAP_ISO_KEYS, CFG_KEY_DELAY_MS);
    ui_init();

    absolute_time_t next_poll = get_absolute_time();
    while (true) {
        keyboard_task();
        if (time_reached(next_poll)) {
            next_poll = make_timeout_time_ms(TOUCH_POLL_MS);
            uint16_t x = 0, y = 0;
            bool down = touch_read(&x, &y);
            if (down) gfx_map_touch(&x, &y);
            ui_touch(down, x, y);
            ui_tick();
        }
    }
}
