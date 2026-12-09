#include "keyboard.h"

#include "pico/stdlib.h"
#include "tusb.h"

static kb_lang_t s_lang;
static kb_host_t s_host;
static bool s_swap_iso;
static uint16_t s_delay;
static volatile uint8_t s_leds;      // host LED state (bit1 = Caps Lock)

#define KEY_CAPSLOCK 0x39

// Apple hosts (iOS in particular) drop keys that arrive too quickly
#define APPLE_MIN_DELAY_MS 12

void keyboard_init(kb_lang_t lang, bool swap_iso, uint16_t key_delay_ms) {
    s_lang = lang;
    s_swap_iso = swap_iso;
    s_delay = key_delay_ms ? key_delay_ms : 1;
    tusb_init();
}

void keyboard_set_host(kb_host_t host) { s_host = host; }
kb_host_t keyboard_get_host(void) { return s_host; }

void keyboard_task(void) { tud_task(); }

bool keyboard_connected(void) { return tud_mounted() && !tud_suspended(); }

static void wait_ms(uint32_t ms) {
    absolute_time_t until = make_timeout_time_ms(ms);
    while (!time_reached(until)) tud_task();
}

static bool send(uint8_t mod, uint8_t key) {
    absolute_time_t until = make_timeout_time_ms(250);
    while (!tud_hid_ready()) {
        tud_task();
        if (time_reached(until) || !tud_mounted()) return false;
    }
    uint8_t keys[6] = {key, 0, 0, 0, 0, 0};
    return tud_hid_keyboard_report(0, mod, key ? keys : NULL);
}

static void stroke(uint8_t mod, uint8_t key) {
    uint16_t d = s_delay;
    if (s_host == HOST_APPLE && d < APPLE_MIN_DELAY_MS) d = APPLE_MIN_DELAY_MS;
    if (mod) { send(mod, 0); wait_ms(d); }   // modifier first: some hosts need it
    send(mod, key);
    wait_ms(d);
    if (mod) { send(mod, 0); wait_ms(d); }   // release key before modifier
    send(0, 0);
    wait_ms(d);
}

static uint32_t utf8_next(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t cp;
    int len;
    if (s[0] < 0x80)      { cp = s[0]; len = 1; }
    else if (s[0] < 0xE0) { cp = s[0] & 0x1F; len = 2; }
    else if (s[0] < 0xF0) { cp = s[0] & 0x0F; len = 3; }
    else                  { cp = s[0] & 0x07; len = 4; }
    for (int i = 1; i < len; i++) {
        if ((s[i] & 0xC0) != 0x80) { *p += i; return 0xFFFD; }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *p += len;
    return cp;
}

int keyboard_type(const char *s) {
    int failed = 0;
    if (!tud_mounted()) return -1;
    if (tud_suspended()) { tud_remote_wakeup(); wait_ms(50); }

    // Caps Lock would invert letter case: switch it off while typing
    bool caps = s_leds & KEYBOARD_LED_CAPSLOCK;
    if (caps) { stroke(0, KEY_CAPSLOCK); wait_ms(50); }

    while (*s) {
        uint32_t cp = utf8_next(&s);
        if (cp == '\r') continue;            // \r\n -> one Enter
        keystroke_t k;
        if (!layout_lookup(s_lang, s_host, s_swap_iso, cp, &k)) { failed++; continue; }
        stroke(k.mod, k.key);
        if (k.dead) stroke(0, 0x2C);         // space resolves the dead key
    }
    if (caps) stroke(0, KEY_CAPSLOCK);
    return failed;
}

// --- TinyUSB HID callbacks -------------------------------------------------

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t type,
                               uint8_t *buffer, uint16_t reqlen) {
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t type,
                           uint8_t const *buffer, uint16_t bufsize) {
    if (type == HID_REPORT_TYPE_OUTPUT && bufsize >= 1) s_leds = buffer[0];
}
