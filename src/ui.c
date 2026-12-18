// Touch UI
//
//   [eyes] --PWR key--> [PIN] --> [OS picker, first run] --> subjects --> entries
//      ^                                                        |
//      +------------------------ idle --------------------------+
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/rand.h"

#include "board.h"
#include "dial.h"
#include "display.h"
#include "eyes.h"
#include "gfx.h"
#include "imu.h"
#include "keyboard.h"
#include "settings.h"
#include "slot.h"
#include "tilt.h"
#include "vault.h"
#include "macros_config.h"

// ---------------------------------------------------------------------------
// Layout constants
// ---------------------------------------------------------------------------
#define HEADER_H     64
#define MARGIN       16
#define LIST_Y       (HEADER_H + 8)
#define ITEM_H       62
#define ITEM_GAP     10
#define PAGER_Y      (gfx_h - 66)
#define PAGER_H      54
#define MAX_BUTTONS  24
#define EYES_FRAME_MS 33
#define PIN_MAX      12
#define PIN_FREE_TRIES 3     // wrong PINs before a waiting time kicks in
#define TILT_FRAME_MS  33
#define TILT_FLASH_MS  250   // selected digit shown green before new numbers appear
#define SWIPE_PX       50    // swipe length that selects a digit
#define KEY_DEBOUNCE   2     // polls (15 ms each) the PWR key must read the same

enum { SCR_EYES, SCR_PIN, SCR_HOST, SCR_SUBJECTS, SCR_ENTRIES };
enum { PIN_IDLE, PIN_CHECKING, PIN_OK };

// Button ids
enum {
    BTN_NONE = -1,
    BTN_BACK = 1000, BTN_PREV, BTN_NEXT, BTN_HOST,
    BTN_HOST_PC, BTN_HOST_APPLE, BTN_HOST_TEST, BTN_HOST_DONE,
    BTN_PIN_RESET, BTN_PIN_OK, BTN_PIN_DEL, BTN_PIN_SET,
    BTN_ITEM = 3000,        // + index
};

typedef struct { int x, y, w, h, id; } button_t;

static struct {
    int screen;
    int resume;             // menu screen to return to after the eyes
    int subject;
    int page;
    bool locked;
    bool host_known;
    // feedback flash on a button after typing
    int flash_id;
    uint16_t flash_color;
    const char *flash_text;
    absolute_time_t flash_until;
    // touch tracking
    bool down;
    int pressed;
    int start_x, start_y, last_x, last_y;
    int up_count;
    bool woke;              // this touch switched the screen on: it does nothing else
    // PIN
    char pin[PIN_MAX + 1];
    int pin_phase;
    bool pin_error;
    bool slot_drag;         // finger is on a reel
    absolute_time_t pin_ok_until;
    int pin_fails;
    absolute_time_t pin_wait_until;
    // PWR key (Enter)
    bool key_down;
    int key_count;
    // tilt PIN entry: four digits (one is the right one), in random directions
    bool tilt;              // tilt entry in use
    bool dial;              // safe-dial entry in use
    bool swipe;             // swipe entry in use (none of them: digit wheels)
    int dial_press_digit;   // digit under the marker when "Set" was pressed
    int pin_len;            // digits entered so far
    int8_t dir_digit[4];    // digit per tilt_dir_t, -1 = empty
    int tilt_flash_dir;
    float tilt_raw[3];      // last IMU sample (for tilt_debug)
    absolute_time_t tilt_flash_until;
    absolute_time_t tilt_last;
    absolute_time_t last_touch;     // shakes are ignored around touches
    absolute_time_t tilt_last_frame;
    // power / animation
    absolute_time_t last_activity;
    absolute_time_t last_frame;
    bool screen_on;
    bool usb_was_connected;
    bool dirty;
    button_t buttons[MAX_BUTTONS];
    int nbuttons;
} ui;

static bool pin_enabled(void) { return vault_encrypted(); }
static bool host_matters(void) { return layout_host_specific(CFG_LANG); }

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------
static void add_button(int x, int y, int w, int h, int id) {
    if (ui.nbuttons < MAX_BUTTONS) ui.buttons[ui.nbuttons++] = (button_t){x, y, w, h, id};
}

static uint16_t pressed_color(int id, uint16_t c) {
    return (ui.down && ui.pressed == id) ? gfx_dim(c) : c;
}

static bool flashing(int id) {
    return ui.flash_id == id && !time_reached(ui.flash_until);
}

// PIN entered with four random digits around the middle (tilt or swipe)
static bool four_digits(void) { return ui.tilt || ui.swipe; }
// Any PIN entry other than the digit wheels
static bool alt_pin(void) { return ui.tilt || ui.dial || ui.swipe; }

// Direction of a swipe in progress on the PIN screen, progress 0..1
static tilt_dir_t swipe_pending(float *prog) {
    *prog = 0;
    if (!ui.swipe || !ui.down || ui.woke || ui.screen != SCR_PIN) return TILT_NONE;
    int dx = ui.last_x - ui.start_x, dy = ui.last_y - ui.start_y;
    float dist = sqrtf((float)(dx * dx + dy * dy));
    if (dist < 12) return TILT_NONE;
    *prog = dist >= SWIPE_PX ? 1.0f : dist / SWIPE_PX;
    if (abs(dx) > abs(dy)) return dx > 0 ? TILT_RIGHT : TILT_LEFT;
    return dy > 0 ? TILT_DOWN : TILT_UP;
}

// A just-entered tilt / dial digit is shown green for a moment
static bool tilt_flashing(void) {
    return ui.tilt_flash_dir != TILT_NONE && !time_reached(ui.tilt_flash_until);
}

static void draw_header(const char *title, bool back, bool host_badge, uint16_t accent) {
    gfx_fill_rect(0, 0, gfx_w, HEADER_H, C_DARK);
    gfx_fill_rect(0, HEADER_H - 3, gfx_w, 3, accent);
    int tx = back ? 70 : MARGIN;
    int right = 44;
    if (host_badge && host_matters()) {
        // tappable OS badge: shows which key combinations are used
        const char *label = keyboard_get_host() == HOST_APPLE ? "Mac" : "PC";
        int bw = 62, bx = gfx_w - 40 - bw, by = 14;
        gfx_fill_round_rect(bx, by, bw, HEADER_H - 31, 10, pressed_color(BTN_HOST, C_PANEL));
        gfx_text_centered(bx + bw / 2, by + 7, label, &Font20, C_WHITE, 0);
        add_button(bx - 6, 0, bw + 12, HEADER_H, BTN_HOST);
        right += bw + 8;
    }
    gfx_text(tx, (HEADER_H - 24) / 2, title, &Font24, C_WHITE, gfx_w - tx - right);
    if (back) {
        gfx_fill_round_rect(8, 8, 52, HEADER_H - 19, 10, pressed_color(BTN_BACK, C_PANEL));
        gfx_text(8 + (52 - 17) / 2, 8 + (HEADER_H - 19 - 24) / 2, "<", &Font24, C_WHITE, 0);
        add_button(0, 0, 70, HEADER_H, BTN_BACK);
    }
    uint16_t dot = keyboard_connected() ? C_GREEN : C_RED;    // USB status
    gfx_fill_round_rect(gfx_w - 30, (HEADER_H - 16) / 2 - 1, 16, 16, 8, dot);
}

static int per_page(int count) {
    int max_no_pager = (gfx_h - LIST_Y) / (ITEM_H + ITEM_GAP);
    if (count <= max_no_pager) return max_no_pager;
    return (PAGER_Y - LIST_Y) / (ITEM_H + ITEM_GAP);
}

static int page_count(int count) {
    int pp = per_page(count);
    return (count + pp - 1) / pp;
}

static void draw_pager(int count) {
    int pages = page_count(count);
    if (pages <= 1) return;
    int bw = 96;
    if (ui.page > 0) {
        gfx_fill_round_rect(MARGIN, PAGER_Y, bw, PAGER_H, 12, pressed_color(BTN_PREV, C_PANEL));
        gfx_text_centered(MARGIN + bw / 2, PAGER_Y + 15, "<", &Font24, C_WHITE, 0);
        add_button(MARGIN, PAGER_Y, bw, PAGER_H, BTN_PREV);
    }
    if (ui.page < pages - 1) {
        int x = gfx_w - MARGIN - bw;
        gfx_fill_round_rect(x, PAGER_Y, bw, PAGER_H, 12, pressed_color(BTN_NEXT, C_PANEL));
        gfx_text_centered(x + bw / 2, PAGER_Y + 15, ">", &Font24, C_WHITE, 0);
        add_button(x, PAGER_Y, bw, PAGER_H, BTN_NEXT);
    }
    char buf[24];
    snprintf(buf, sizeof buf, "%d/%d", ui.page + 1, pages);
    gfx_text_centered(gfx_w / 2, PAGER_Y + 17, buf, &Font20, C_GREY, 0);
}

static void draw_subjects(void) {
    draw_header("Subjects", false, true, C_ACCENT);
    int n = vault_subject_count(), pp = per_page(n);
    for (int k = 0; k < pp; k++) {
        int i = ui.page * pp + k;
        if (i >= n) break;
        uint16_t color = vault_subject_color(i);
        int y = LIST_Y + k * (ITEM_H + ITEM_GAP);
        uint16_t bg = pressed_color(BTN_ITEM + i, color);
        uint16_t fg = gfx_contrast(color);
        gfx_fill_round_rect(MARGIN, y, gfx_w - 2 * MARGIN, ITEM_H, 14, bg);
        gfx_text(MARGIN + 18, y + (ITEM_H - 24) / 2, vault_subject_name(i), &Font24, fg,
                 gfx_w - 2 * MARGIN - 100);
        char cnt[8];
        snprintf(cnt, sizeof cnt, "%d", vault_entry_count(i));
        gfx_text(gfx_w - MARGIN - 60, y + (ITEM_H - 20) / 2, cnt, &Font20, fg, 0);
        gfx_text(gfx_w - MARGIN - 30, y + (ITEM_H - 24) / 2, ">", &Font24, fg, 0);
        add_button(MARGIN, y, gfx_w - 2 * MARGIN, ITEM_H, BTN_ITEM + i);
    }
    draw_pager(n);
}

static void draw_entries(void) {
    uint16_t color = vault_subject_color(ui.subject);
    draw_header(vault_subject_name(ui.subject), true, true, color);
    int n = vault_entry_count(ui.subject), pp = per_page(n);
    for (int k = 0; k < pp; k++) {
        int i = ui.page * pp + k;
        if (i >= n) break;
        int y = LIST_Y + k * (ITEM_H + ITEM_GAP);
        int w = gfx_w - 2 * MARGIN;
        bool fl = flashing(BTN_ITEM + i);
        uint16_t bg = fl ? ui.flash_color : pressed_color(BTN_ITEM + i, C_PANEL);
        gfx_fill_round_rect(MARGIN, y, w, ITEM_H, 14, bg);
        if (!fl) gfx_fill_round_rect(MARGIN, y, 10, ITEM_H, 5, color);
        const char *label = fl ? ui.flash_text : vault_entry_label(ui.subject, i);
        gfx_text(MARGIN + 26, y + (ITEM_H - 24) / 2, label, &Font24,
                 fl ? gfx_contrast(bg) : C_WHITE, w - 40);
        add_button(MARGIN, y, w, ITEM_H, BTN_ITEM + i);
    }
    draw_pager(n);
}

static void draw_host_choice(int id, int y, int h, const char *title, const char *sub, bool selected) {
    int w = gfx_w - 2 * MARGIN;
    uint16_t bg = pressed_color(id, selected ? C_ACCENT : C_PANEL);
    gfx_fill_round_rect(MARGIN, y, w, h, 16, bg);
    int pad = (h - 24 - 20 - 8) / 2;
    gfx_text(MARGIN + 22, y + pad, title, &Font24, C_WHITE, w - 80);
    gfx_text(MARGIN + 22, y + pad + 32, sub, &Font20, selected ? C_WHITE : C_GREY, w - 84);
    if (selected) {
        gfx_fill_round_rect(MARGIN + w - 52, y + h / 2 - 16, 32, 32, 16, C_WHITE);
        gfx_fill_round_rect(MARGIN + w - 44, y + h / 2 - 8, 16, 16, 8, C_ACCENT);
    }
    add_button(MARGIN, y, w, h, id);
}

static void draw_host(void) {
    draw_header("Type into...", ui.host_known, false, C_ACCENT);
    bool apple = ui.host_known && keyboard_get_host() == HOST_APPLE;
    bool pc = ui.host_known && !apple;
    bool compact = gfx_h < 400;                 // landscape
    int ch = compact ? 70 : 92, cgap = compact ? 8 : 12;
    int y = LIST_Y + 4;
    draw_host_choice(BTN_HOST_PC, y, ch, "PC", "Linux/Windows", pc);
    y += ch + cgap;
    draw_host_choice(BTN_HOST_APPLE, y, ch, "Apple", "Mac/iPhone/iPad", apple);
    y += ch + cgap;
    if (!ui.host_known) {
        gfx_text_centered(gfx_w / 2, y + 12, "Choose your device", &Font20, C_GREY, 0);
        return;
    }
    int w = gfx_w - 2 * MARGIN, h = compact ? 52 : 58;
    bool fl = flashing(BTN_HOST_TEST);
    uint16_t bg = fl ? ui.flash_color : pressed_color(BTN_HOST_TEST, C_PANEL);
    gfx_fill_round_rect(MARGIN, y, w, h, 14, bg);
    gfx_text_centered(gfx_w / 2, y + (h - 24) / 2, fl ? ui.flash_text : "Type test text",
                      &Font24, fl ? gfx_contrast(bg) : C_WHITE, w - 20);
    add_button(MARGIN, y, w, h, BTN_HOST_TEST);
    if (y + h + 32 < PAGER_Y)
        gfx_text_centered(gfx_w / 2, y + h + 10, "Focus a text field first", &Font20, C_GREY, 0);

    int dy = PAGER_Y;
    gfx_fill_round_rect(MARGIN, dy, w, PAGER_H, 14, pressed_color(BTN_HOST_DONE, C_GREEN));
    gfx_text_centered(gfx_w / 2, dy + (PAGER_H - 24) / 2, "Done", &Font24, C_BLACK, 0);
    add_button(MARGIN, dy, w, PAGER_H, BTN_HOST_DONE);
}

#define PIN_BTN_H 56

static void draw_tilt_pin(bool waiting);
static void draw_dial_pin(bool waiting);

static void pin_layout(void) {
    int top = HEADER_H + 20, bottom = gfx_h - PIN_BTN_H - 24;
    slot_layout(MARGIN + 8, top, gfx_w - 2 * MARGIN - 16, bottom - top);
}

static void draw_pin(void) {
    bool waiting = !time_reached(ui.pin_wait_until);
    char title[32];
    uint16_t accent = C_ACCENT, band = RGB565(58, 58, 70);
    if (ui.pin_phase == PIN_CHECKING) {
        snprintf(title, sizeof title, "Checking...");
    } else if (ui.pin_phase == PIN_OK) {
        snprintf(title, sizeof title, "Unlocked");
        accent = C_GREEN;
        band = RGB565(22, 101, 52);
    } else if (waiting) {
        int secs = (int)(absolute_time_diff_us(get_absolute_time(), ui.pin_wait_until) / 1000000) + 1;
        snprintf(title, sizeof title, "Try again in %ds", secs);
        accent = C_RED;
        band = RGB565(127, 29, 29);
    } else if (ui.pin_error) {
        snprintf(title, sizeof title, "Wrong PIN");
        accent = C_RED;
        band = RGB565(127, 29, 29);
    } else {
        snprintf(title, sizeof title, "Enter PIN");
    }
#if CFG_TILT_DEBUG
    if ((ui.tilt || ui.dial) && ui.pin_phase == PIN_IDLE && !waiting)    // raw IMU values in 1/100 g
        snprintf(title, sizeof title, "x%+d y%+d z%+d", (int)(ui.tilt_raw[0] * 100),
                 (int)(ui.tilt_raw[1] * 100), (int)(ui.tilt_raw[2] * 100));
#endif
    draw_header(title, false, false, accent);
    if (four_digits()) { draw_tilt_pin(waiting); return; }
    if (ui.dial) { draw_dial_pin(waiting); return; }

    pin_layout();
    slot_draw(band);

    bool busy = ui.pin_phase != PIN_IDLE;
    int y = gfx_h - PIN_BTN_H - 12, gapx = 12;
    int w = (gfx_w - 2 * MARGIN - gapx) / 2;
    gfx_fill_round_rect(MARGIN, y, w, PIN_BTN_H, 14, pressed_color(BTN_PIN_RESET, busy ? C_DARK : C_PANEL));
    gfx_text_centered(MARGIN + w / 2, y + (PIN_BTN_H - 24) / 2, "Reset", &Font24, C_WHITE, 0);
    add_button(MARGIN, y, w, PIN_BTN_H, BTN_PIN_RESET);

    int x = MARGIN + w + gapx;
    uint16_t ok = (busy || waiting) ? C_DARK : C_ACCENT;
    gfx_fill_round_rect(x, y, w, PIN_BTN_H, 14, pressed_color(BTN_PIN_OK, ok));
    gfx_text_centered(x + w / 2, y + (PIN_BTN_H - 24) / 2, "OK", &Font24,
                      (busy || waiting) ? C_GREY : C_WHITE, 0);
    add_button(x, y, w, PIN_BTN_H, BTN_PIN_OK);
}

// ---- tilt PIN entry -------------------------------------------------------
// Four random digits in random directions. Exactly one of them is the right
// next PIN digit (the PIN is in the firmware for this, see gen_config.py).
// Past the end of the PIN all four are random, so the length isn't shown.
static void tilt_new_numbers(void) {
    static const char pin[] = CFG_PIN_SHOWN;
    int8_t d[4];
    int n = 0;
    if (ui.pin_len < (int)sizeof pin - 1) d[n++] = (int8_t)(pin[ui.pin_len] - '0');
    while (n < 4) {
        int8_t c = (int8_t)(get_rand_32() % 10);
        bool dup = false;
        for (int i = 0; i < n; i++) dup |= d[i] == c;
        if (!dup) d[n++] = c;
    }
    for (int i = 3; i > 0; i--) {
        int j = (int)(get_rand_32() % (uint32_t)(i + 1));
        int8_t t = d[i]; d[i] = d[j]; d[j] = t;
    }
    memcpy(ui.dir_digit, d, sizeof d);
    ui.dirty = true;
}

// Start (or restart) tilt / dial PIN entry
static void imu_pin_start(void) {
    memset(ui.pin, 0, sizeof ui.pin);
    ui.pin_len = 0;
    ui.tilt_flash_dir = TILT_NONE;
    if (ui.dial) {
        dial_reset();
    } else {
        tilt_new_numbers();
        tilt_reset();
    }
    ui.tilt_last_frame = get_absolute_time();
}

static void draw_tilt_tile(int cx, int cy, int size, int dir, bool active) {
    int d = ui.dir_digit[dir];
    int x = cx - size / 2, y = cy - size / 2;
    float prog = 0;
    bool fl = ui.tilt_flash_dir == dir && !time_reached(ui.tilt_flash_until);
    tilt_dir_t pend = ui.swipe ? swipe_pending(&prog) : tilt_holding(&prog);
    bool held = active && pend == (tilt_dir_t)dir && d >= 0;
    uint16_t bg = d < 0 ? C_DARK : fl ? C_GREEN : held ? gfx_dim(C_ACCENT) : C_PANEL;
    gfx_fill_round_rect(x, y, size, size, 14, bg);
    if (held) gfx_fill_rect(x + 10, y + size - 10, (int)((size - 20) * prog), 4, C_WHITE);
    if (d < 0) return;
    const font_t *f = &Font24;
    int sc = size >= 56 ? 2 : 1;
    int gw = f->Width * sc, gh = f->Height * sc;
    gfx_char_scaled(cx - gw / 2, cy - gh / 2, (char)('0' + d), f,
                    fl ? C_BLACK : active ? C_WHITE : C_GREY, sc);
}

// Entered digits as dots; returns the y below them
static int draw_pin_dots(void) {
    int n = four_digits() ? ui.pin_len : CFG_PIN_LEN, dot = 14, dgap = 10;
    int dx = (gfx_w - (n * dot + (n - 1) * dgap)) / 2, dy = HEADER_H + 14;
    for (int i = 0; i < n; i++)
        gfx_fill_round_rect(dx + i * (dot + dgap), dy, dot, dot, dot / 2,
                            i < ui.pin_len ? C_WHITE : C_PANEL);
    return dy + dot + 12;
}

// "Delete" on the left, another button on the right
static void draw_pin_buttons(bool active, int right_id, const char *right_label) {
    int y = gfx_h - PIN_BTN_H - 12, gapx = 12;
    int w = (gfx_w - 2 * MARGIN - gapx) / 2;
    bool can_del = active && ui.pin_len > 0;
    gfx_fill_round_rect(MARGIN, y, w, PIN_BTN_H, 14, pressed_color(BTN_PIN_DEL, can_del ? C_PANEL : C_DARK));
    gfx_text_centered(MARGIN + w / 2, y + (PIN_BTN_H - 24) / 2, "Delete", &Font24,
                      can_del ? C_WHITE : C_GREY, 0);
    add_button(MARGIN, y, w, PIN_BTN_H, BTN_PIN_DEL);

    int x = MARGIN + w + gapx;
    bool can_right = active && (right_id != BTN_PIN_OK || ui.pin_len > 0);
    gfx_fill_round_rect(x, y, w, PIN_BTN_H, 14, pressed_color(right_id, can_right ? C_ACCENT : C_DARK));
    gfx_text_centered(x + w / 2, y + (PIN_BTN_H - 24) / 2, right_label, &Font24,
                      can_right ? C_WHITE : C_GREY, 0);
    add_button(x, y, w, PIN_BTN_H, right_id);
}

static void draw_tilt_pin(bool waiting) {
    bool busy = ui.pin_phase != PIN_IDLE;
    bool active = !busy && !waiting;

    // four tiles around the middle
    int top = draw_pin_dots(), bottom = gfx_h - PIN_BTN_H - 20;
    int cx = gfx_w / 2, cy = (top + bottom) / 2;
    int size = (bottom - top - 12) / 3;
    if (size > 76) size = 76;
    int offy = size + 6;
    int offx = offy * 3 / 2;
    if (offx > gfx_w / 2 - size / 2 - MARGIN) offx = gfx_w / 2 - size / 2 - MARGIN;
    draw_tilt_tile(cx, cy - offy, size, TILT_UP, active);
    draw_tilt_tile(cx + offx, cy, size, TILT_RIGHT, active);
    draw_tilt_tile(cx, cy + offy, size, TILT_DOWN, active);
    draw_tilt_tile(cx - offx, cy, size, TILT_LEFT, active);

    // ball showing the current tilt (or swipe); it reaches a tile when that selects
    float tx = 0, ty = 0;
    if (ui.tilt) {
        tilt_position(&tx, &ty);
    } else if (ui.down) {
        tx = (float)(ui.last_x - ui.start_x) / SWIPE_PX;
        ty = (float)(ui.last_y - ui.start_y) / SWIPE_PX;
    }
    if (tx > 1.2f) tx = 1.2f; else if (tx < -1.2f) tx = -1.2f;
    if (ty > 1.2f) ty = 1.2f; else if (ty < -1.2f) ty = -1.2f;
    int r = 11;
    int bx = cx + (int)(tx * (offx - size / 2)), by = cy + (int)(ty * (offy - size / 2));
    gfx_fill_round_rect(cx - 4, cy - 4, 8, 8, 4, C_PANEL);
    gfx_fill_round_rect(bx - r, by - r, 2 * r, 2 * r, r,
                        active && !(ui.tilt && tilt_wait_neutral()) ? C_WHITE : C_GREY);

    draw_pin_buttons(active, BTN_PIN_OK, "Enter");      // same as the PWR key
}

// ---- safe-dial PIN entry ----------------------------------------------------
static void draw_dial_pin(bool waiting) {
    bool busy = ui.pin_phase != PIN_IDLE;
    bool active = !busy && !waiting;
    bool fl = tilt_flashing();

    int top = draw_pin_dots(), bottom = gfx_h - PIN_BTN_H - 20;
    int cx = gfx_w / 2, cy = (top + bottom) / 2;
    int R = (bottom - top) / 2;
    if (R > (gfx_w - 2 * MARGIN) / 2) R = (gfx_w - 2 * MARGIN) / 2;
    int wr = R > 110 ? 30 : 22;                     // marker window radius
    int rr = R - wr - 4;                            // radius of the digit ring

    gfx_fill_round_rect(cx - R, cy - R, 2 * R, 2 * R, R, C_DARK);
    // fixed marker window at the top
    uint16_t win = fl ? C_GREEN : active ? C_ACCENT : C_PANEL;
    gfx_fill_round_rect(cx - wr, cy - rr - wr, 2 * wr, 2 * wr, wr, win);

    const font_t *f = &Font24;
    int sc = wr >= 30 ? 2 : 1;
    int sel = dial_digit();
    float base = dial_angle();
    for (int i = 0; i < 10; i++) {
        float a = (base + i * DIAL_STEP_DEG) * 0.01745329f;   // clockwise from the top
        int x = cx + (int)lroundf(rr * sinf(a)), y = cy - (int)lroundf(rr * cosf(a));
        bool in_win = i == sel && !dial_moving();
        int s = in_win ? sc : 1;
        uint16_t c = in_win ? (fl ? C_BLACK : C_WHITE) : active ? RGB565(170, 170, 180) : C_GREY;
        gfx_char_scaled(x - f->Width * s / 2, y - f->Height * s / 2, (char)('0' + i), f, c, s);
    }
    // hub with a tick towards the marker, so the dial reads as a knob
    int hub = rr / 3;
    gfx_fill_round_rect(cx - hub, cy - hub, 2 * hub, 2 * hub, hub, C_PANEL);
    gfx_fill_round_rect(cx - 3, cy - hub + 6, 6, hub / 2, 3, active ? C_WHITE : C_GREY);

    draw_pin_buttons(active, BTN_PIN_SET, "Set");
}

static void render(void) {
    ui.nbuttons = 0;
    if (ui.screen == SCR_EYES) {
        eyes_draw();
    } else {
        gfx_clear(C_BLACK);
        switch (ui.screen) {
        case SCR_PIN:      draw_pin(); break;
        case SCR_HOST:     draw_host(); break;
        case SCR_SUBJECTS: draw_subjects(); break;
        case SCR_ENTRIES:  draw_entries(); break;
        }
    }
    display_flush();
    ui.dirty = false;
}

// ---------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------
static void go(int screen) {
    if (screen == SCR_SUBJECTS || screen == SCR_ENTRIES) ui.resume = screen;
    if (screen != ui.screen) ui.page = (screen == SCR_ENTRIES && ui.screen == SCR_EYES) ? ui.page : 0;
    if (screen == SCR_EYES) {
        eyes_reset();
        ui.last_frame = get_absolute_time();
    }
    ui.screen = screen;
    ui.flash_id = BTN_NONE;
    ui.dirty = true;
}

// Continue after the PIN (or without one)
static void unlocked(void) {
    ui.locked = false;
    ui.pin_fails = 0;
    if (host_matters() && !ui.host_known) go(SCR_HOST);
    else go(ui.resume);
}

static void leave_eyes(void) {
    if (ui.locked && pin_enabled()) {
        memset(ui.pin, 0, sizeof ui.pin);
        ui.pin_error = false;
        ui.pin_phase = PIN_IDLE;
        slot_init(CFG_PIN_LEN);
        pin_layout();
        if (alt_pin()) imu_pin_start();
        go(SCR_PIN);
    } else {
        unlocked();
    }
}

static void set_host(kb_host_t host) {
    bool changed = !ui.host_known || keyboard_get_host() != host;
    keyboard_set_host(host);
    ui.host_known = true;
    if (changed) {
        settings_t s;
        settings_load(&s);
        s.host = (uint8_t)host;
        settings_save(&s);
    }
    ui.dirty = true;
}

static void flash(int id, uint16_t color, const char *text, uint32_t ms) {
    ui.flash_id = id;
    ui.flash_color = color;
    ui.flash_text = text;
    ui.flash_until = make_timeout_time_ms(ms);
    ui.dirty = true;
}

static void type_text(int id, const char *text) {
    if (!keyboard_connected()) {
        flash(id, C_RED, "USB not connected", 1200);
        return;
    }
    flash(id, C_ACCENT, "Typing...", 60000);
    render();
    int failed = keyboard_type(text);
    if (failed) flash(id, C_RED, "Done (chars skipped)", 1500);
    else        flash(id, C_GREEN, id == BTN_HOST_TEST ? "Typed - check it" : "Done", 900);
}

static void type_test(void) {
    // Everything that differs between PC and Apple layouts
    const char *t = CFG_LANG == LANG_DE
        ? "@ \xE2\x82\xAC { } [ ] \\ | ~ < > ^ \xC2\xB0 \xC3\xA4 \xC3\xB6 \xC3\xBC \xC3\x9F"
        : "@ # $ { } [ ] \\ | ~ < > ^ ` \"";
    type_text(BTN_HOST_TEST, t);
}

// Check the PIN in ui.pin
static void pin_check(void) {
    ui.pin_error = false;
    ui.pin_phase = PIN_CHECKING;
    render();                                       // "Checking..." during key derivation
    bool ok = vault_unlock(ui.pin, keyboard_task);
    memset(ui.pin, 0, sizeof ui.pin);
    if (ok) {
        ui.pin_phase = PIN_OK;                      // short green confirmation
        ui.pin_ok_until = make_timeout_time_ms(350);
    } else {
        ui.pin_phase = PIN_IDLE;
        ui.pin_error = true;
        slot_init(CFG_PIN_LEN);                     // start over from 0
        if (alt_pin()) imu_pin_start();
        if (++ui.pin_fails >= PIN_FREE_TRIES) {     // 5 s, 10 s, 20 s ... max 5 min
            int shift = ui.pin_fails - PIN_FREE_TRIES;
            uint32_t secs = 5u << (shift > 6 ? 6 : shift);
            if (secs > 300) secs = 300;
            ui.pin_wait_until = make_timeout_time_ms(secs * 1000);
        }
    }
    ui.dirty = true;
}

static void pin_ok(void) {
    if (ui.pin_phase != PIN_IDLE || !time_reached(ui.pin_wait_until) || slot_moving()) return;
    slot_get_pin(ui.pin);
    pin_check();
}

// A direction was selected by tilting
static void tilt_select(tilt_dir_t dir) {
    int d = ui.dir_digit[dir];
    if (d < 0 || ui.pin_len >= PIN_MAX) return;
    ui.pin[ui.pin_len++] = (char)('0' + d);
    ui.pin[ui.pin_len] = 0;
    ui.pin_error = false;
    ui.tilt_flash_dir = dir;
    ui.tilt_flash_until = make_timeout_time_ms(TILT_FLASH_MS);
    ui.last_activity = get_absolute_time();
    ui.dirty = true;
}

static void pin_key(int id) {
    if (ui.pin_phase != PIN_IDLE) return;
    if (ui.dial) {
        if (!time_reached(ui.pin_wait_until) || tilt_flashing()) return;
        if (id == BTN_PIN_DEL && ui.pin_len > 0) {
            ui.pin[--ui.pin_len] = 0;
            dial_reset();
        }
        if (id == BTN_PIN_SET && ui.pin_len < CFG_PIN_LEN) {
            ui.pin[ui.pin_len++] = (char)('0' + ui.dial_press_digit);
            ui.pin[ui.pin_len] = 0;
            ui.tilt_flash_dir = 0;                  // green marker, then a new random position
            ui.tilt_flash_until = make_timeout_time_ms(TILT_FLASH_MS);
        }
        ui.pin_error = false;
        ui.dirty = true;
        return;
    }
    if (four_digits()) {
        if (!time_reached(ui.pin_wait_until)) return;
        if (id == BTN_PIN_OK) {                     // Enter: check what was entered
            if (ui.pin_len == 0) return;
            ui.tilt_flash_dir = TILT_NONE;          // don't wait for the green flash
            pin_check();
            return;
        }
        if (tilt_flashing()) return;
        if (id == BTN_PIN_DEL && ui.pin_len > 0) {
            ui.pin[--ui.pin_len] = 0;
            tilt_new_numbers();
        }
        ui.pin_error = false;
        ui.dirty = true;
        return;
    }
    if (id == BTN_PIN_RESET) {
        ui.pin_error = false;
        slot_init(CFG_PIN_LEN);
    }
    if (id == BTN_PIN_OK) pin_ok();
    ui.dirty = true;
}

static int list_count(void) {
    return ui.screen == SCR_SUBJECTS ? vault_subject_count() : vault_entry_count(ui.subject);
}

static void page_step(int d) {
    int p = ui.page + d;
    if (p >= 0 && p < page_count(list_count())) { ui.page = p; ui.flash_id = BTN_NONE; ui.dirty = true; }
}

static void activate(int id) {
    switch (ui.screen) {
    case SCR_PIN:
        pin_key(id);
        return;
    case SCR_HOST:
        if (id == BTN_HOST_PC)    set_host(HOST_PC);
        if (id == BTN_HOST_APPLE) set_host(HOST_APPLE);
        if (id == BTN_HOST_TEST)  type_test();
        if (id == BTN_HOST_DONE || id == BTN_BACK) go(ui.resume);
        return;
    }
    if (id == BTN_BACK) { go(SCR_SUBJECTS); return; }
    if (id == BTN_HOST) { go(SCR_HOST); return; }
    if (id == BTN_PREV) { page_step(-1); return; }
    if (id == BTN_NEXT) { page_step(+1); return; }
    if (id >= BTN_ITEM) {
        int i = id - BTN_ITEM;
        if (ui.screen == SCR_SUBJECTS) {
            ui.subject = i;
            go(SCR_ENTRIES);
        } else {
            type_text(id, vault_entry_text(ui.subject, i));
        }
    }
}

static int hit(int x, int y) {
    for (int i = 0; i < ui.nbuttons; i++) {
        button_t *b = &ui.buttons[i];
        if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) return b->id;
    }
    return BTN_NONE;
}

static void screen_power(bool on) {
    if (on == ui.screen_on) return;
    ui.screen_on = on;
    display_set_brightness(on ? CFG_BRIGHTNESS : 0);
    if (on) ui.dirty = true;
}

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------
void ui_init(void) {
    memset(&ui, 0, sizeof ui);
    ui.flash_id = BTN_NONE;
    ui.pressed = BTN_NONE;
    ui.resume = SCR_SUBJECTS;
    ui.locked = pin_enabled();
    ui.last_activity = get_absolute_time();
    ui.tilt_flash_dir = TILT_NONE;
    ui.tilt_last = get_absolute_time();
    gpio_init(PIN_KEY);                             // PWR key, external 10K pull-up
    gpio_set_dir(PIN_KEY, GPIO_IN);
    gpio_pull_up(PIN_KEY);
    bool imu = pin_enabled() && imu_init();         // tilt PIN entry, shake to lock
    ui.tilt = imu && CFG_PIN_INPUT == 1;
    ui.dial = imu && CFG_PIN_INPUT == 2;
    ui.swipe = pin_enabled() && CFG_PIN_INPUT == 3;  // touch only, no IMU needed

    settings_t s;
    settings_load(&s);
    if (s.host == HOST_PC || s.host == HOST_APPLE) {
        keyboard_set_host((kb_host_t)s.host);
        ui.host_known = true;
    } else if (CFG_DEFAULT_HOST >= 0) {
        keyboard_set_host((kb_host_t)CFG_DEFAULT_HOST);
        ui.host_known = true;
    }

    go(SCR_EYES);
    eyes_update(0, false, 0, 0);
    render();
    ui.screen_on = false;
    screen_power(true);
}

void ui_touch(bool down, uint16_t x, uint16_t y) {
    if (down || ui.down) ui.last_touch = get_absolute_time();
    if (down) {
        ui.up_count = 0;
        ui.last_activity = get_absolute_time();
        if (ui.screen == SCR_PIN && !alt_pin() && (ui.slot_drag || (!ui.down && ui.pin_phase == PIN_IDLE &&
                                                     slot_hit(x, y)))) {
            if (!ui.down) {
                ui.down = true; ui.slot_drag = true; ui.pressed = BTN_NONE;
                if (time_reached(ui.pin_wait_until)) ui.pin_error = false;
            }
            slot_touch(true, x, y);
            ui.dirty = true;
            return;
        }
        if (!ui.down) {                         // press
            bool was_off = !ui.screen_on;
            screen_power(true);
            ui.down = true;
            ui.start_x = ui.last_x = x;
            ui.start_y = ui.last_y = y;
            ui.woke = was_off;
            ui.pressed = (was_off || ui.screen == SCR_EYES) ? BTN_NONE : hit(x, y);
            if (ui.pressed == BTN_PIN_SET) ui.dial_press_digit = dial_digit();   // before the tap jolts it
            if (ui.pressed != BTN_NONE) ui.dirty = true;
        } else {
            if (ui.swipe && ui.screen == SCR_PIN && (abs(x - ui.last_x) + abs(y - ui.last_y)) > 2)
                ui.dirty = true;                    // ball follows the finger
            ui.last_x = x;
            ui.last_y = y;
        }
        return;
    }
    if (!ui.down) return;
    if (++ui.up_count < 2) return;              // debounce release

    ui.down = false;
    if (ui.slot_drag) {
        ui.slot_drag = false;
        slot_touch(false, 0, 0);
        return;
    }
    int pressed = ui.pressed;
    ui.pressed = BTN_NONE;
    ui.last_activity = get_absolute_time();
    ui.dirty = true;

    if (ui.screen == SCR_EYES) return;          // only the PWR key leaves the eyes (on_key)

    int dx = ui.last_x - ui.start_x, dy = ui.last_y - ui.start_y;
    if ((ui.screen == SCR_SUBJECTS || ui.screen == SCR_ENTRIES) && (dx * dx + dy * dy) > 60 * 60) {
        // swipe: up/down = page, right = back
        if (abs(dy) > abs(dx)) page_step(dy < 0 ? +1 : -1);
        else if (dx > 0 && ui.screen == SCR_ENTRIES) go(SCR_SUBJECTS);
        return;
    }
    if (ui.screen == SCR_PIN && ui.swipe && (dx * dx + dy * dy) >= SWIPE_PX * SWIPE_PX) {
        // swipe towards a digit
        if (!ui.woke && ui.pin_phase == PIN_IDLE && time_reached(ui.pin_wait_until) && !tilt_flashing()) {
            if (abs(dx) > abs(dy)) tilt_select(dx > 0 ? TILT_RIGHT : TILT_LEFT);
            else                   tilt_select(dy > 0 ? TILT_DOWN : TILT_UP);
        }
        return;
    }
    if (pressed != BTN_NONE && hit(ui.last_x, ui.last_y) == pressed) activate(pressed);
}

// Read the IMU, turn tilts into digits, redraw the moving ball
// After a tilt / swipe digit was shown green: the digits move to new places.
// The PIN is only checked when Enter (PWR key or button) is pressed.
static void four_digits_tick(void) {
    if (ui.tilt_flash_dir != TILT_NONE && time_reached(ui.tilt_flash_until)) {
        ui.tilt_flash_dir = TILT_NONE;
        tilt_new_numbers();
        ui.dirty = true;
    }
}

static void tilt_tick(absolute_time_t now, const float a[3], uint32_t dt) {
    tilt_dir_t dir = tilt_update(a, dt);

    float tx, ty;
    tilt_position(&tx, &ty);
    if (tx * tx + ty * ty > 0.25f) ui.last_activity = now;   // tilting counts as activity

    bool can_select = ui.pin_phase == PIN_IDLE && time_reached(ui.pin_wait_until) && !tilt_flashing();
    if (dir != TILT_NONE && can_select) tilt_select(dir);
    if (absolute_time_diff_us(ui.tilt_last_frame, now) >= TILT_FRAME_MS * 1000) {
        ui.tilt_last_frame = now;
        ui.dirty = true;
    }
}

static void dial_tick(absolute_time_t now) {
    if (dial_moving()) ui.last_activity = now;      // turning counts as activity
    if (ui.tilt_flash_dir != TILT_NONE && time_reached(ui.tilt_flash_until)) {
        ui.tilt_flash_dir = TILT_NONE;
        if (ui.pin_len >= CFG_PIN_LEN) pin_check(); // all digits there: check right away
        else dial_reset();                          // new random position for the next digit
        ui.dirty = true;
    }
    if (absolute_time_diff_us(ui.tilt_last_frame, now) >= TILT_FRAME_MS * 1000) {
        ui.tilt_last_frame = now;
        if (dial_moving()) ui.dirty = true;
    }
}

static void lock_now(void) {
    ui.locked = true;
    vault_lock();                                   // wipe decrypted texts from RAM
    if (ui.screen != SCR_EYES) go(SCR_EYES);
}

// Shake: lock (does nothing on the PIN screen)
static void on_shake(void) {
    if (ui.screen == SCR_PIN) return;
    if (pin_enabled() && !ui.locked) {
        printf("shake: locked\n");
        lock_now();
    }
}

// Read the IMU every cycle (also with the screen off, so a shake always locks)
static void imu_tick(absolute_time_t now) {
    if (!imu_present()) return;
    int64_t dt = absolute_time_diff_us(ui.tilt_last, now) / 1000;
    ui.tilt_last = now;
    if (dt > 100) dt = 100;
    float a[3], cw = 0;
    bool ok = imu_read(a, &cw);
#if CFG_TILT_DEBUG
    static absolute_time_t next_log;
    if (time_reached(next_log)) {
        next_log = make_timeout_time_ms(500);
        if (ok) printf("imu: %+.2f %+.2f %+.2f g\n", a[0], a[1], a[2]);
        else    printf("imu: read failed\n");
    }
    if (!ok) { a[0] = a[1] = a[2] = 9.99f; }
    memcpy(ui.tilt_raw, a, sizeof a);
    if (ui.screen == SCR_PIN) ui.dirty = true;
#endif
    if (!ok) return;
    if (absolute_time_diff_us(ui.last_touch, now) < 400 * 1000) shake_reset();   // taps
    else if (shake_update(a, (uint32_t)dt)) on_shake();
    if (shake_active()) tilt_disarm();             // no digit from shaking around
    dial_update(cw, a, (uint32_t)dt);               // always: learns the gyro offset
    if (ui.screen == SCR_PIN && ui.tilt && ui.screen_on) tilt_tick(now, a, (uint32_t)dt);
    if (ui.screen == SCR_PIN && ui.dial && ui.screen_on) dial_tick(now);
}

// PWR key next to BOOT: leaves the eyes screen, Enter on the PIN screen
static void on_key(void) {
    ui.last_activity = get_absolute_time();
    if (!ui.screen_on) { screen_power(true); return; }     // waking does nothing else
    if (ui.down) return;
    if (ui.screen == SCR_EYES) { leave_eyes(); return; }
    if (ui.screen != SCR_PIN) return;
    if (ui.dial) {
        ui.dial_press_digit = dial_digit();
        pin_key(BTN_PIN_SET);
    } else {
        pin_key(BTN_PIN_OK);
    }
}

// Debounced press of the PWR key (active low)
static void key_tick(void) {
    bool down = !gpio_get(PIN_KEY);
    if (down == ui.key_down) { ui.key_count = 0; return; }
    if (++ui.key_count < KEY_DEBOUNCE) return;
    ui.key_count = 0;
    ui.key_down = down;
    if (down) on_key();
}

void ui_tick(void) {
    absolute_time_t now = get_absolute_time();
    int64_t idle_ms = absolute_time_diff_us(ui.last_activity, now) / 1000;

    if (!ui.down) {
        if (pin_enabled() && !ui.locked && CFG_LOCK_AFTER_S > 0 &&
            idle_ms > (int64_t)CFG_LOCK_AFTER_S * 1000) {
            lock_now();
        }
        bool to_eyes = CFG_EYES_AFTER_S > 0 && idle_ms > (int64_t)CFG_EYES_AFTER_S * 1000;
        bool to_off  = CFG_OFF_AFTER_S > 0 && idle_ms > (int64_t)CFG_OFF_AFTER_S * 1000;
        if ((to_eyes || to_off || ui.locked) && ui.screen != SCR_EYES && ui.screen != SCR_PIN)
            go(SCR_EYES);
        if (to_off) screen_power(false);
    }

    bool usb = keyboard_connected();
    if (usb != ui.usb_was_connected) { ui.usb_was_connected = usb; ui.dirty = true; }

    if (ui.flash_id != BTN_NONE && time_reached(ui.flash_until)) { ui.flash_id = BTN_NONE; ui.dirty = true; }

    imu_tick(now);
    key_tick();
    if (!ui.screen_on) return;
    if (ui.screen == SCR_PIN && four_digits()) four_digits_tick();
    if (ui.screen == SCR_PIN && !time_reached(ui.pin_wait_until)) {
        static int64_t last_s = -1;
        int64_t sec = absolute_time_diff_us(now, ui.pin_wait_until) / 1000000;
        if (sec != last_s) { last_s = sec; ui.dirty = true; }
    } else if (ui.screen == SCR_PIN && ui.pin_fails >= PIN_FREE_TRIES && ui.pin_error) {
        ui.pin_error = false;                       // waiting time over
        ui.dirty = true;
    }
    if (ui.screen == SCR_PIN) {
        int64_t dt = absolute_time_diff_us(ui.last_frame, now) / 1000;
        if (dt >= EYES_FRAME_MS) {
            ui.last_frame = now;
            if (dt > 100) dt = EYES_FRAME_MS;
            if (slot_update((uint32_t)dt)) ui.dirty = true;
        }
        if (ui.pin_phase == PIN_OK && time_reached(ui.pin_ok_until)) {
            ui.pin_phase = PIN_IDLE;
            slot_init(CFG_PIN_LEN);                 // don't leave the PIN on screen
            if (alt_pin()) imu_pin_start();
            unlocked();
        }
    }
    if (ui.screen == SCR_EYES) {
        int64_t dt = absolute_time_diff_us(ui.last_frame, now) / 1000;
        if (dt >= EYES_FRAME_MS) {
            ui.last_frame = now;
            eyes_update((uint32_t)dt, ui.down, ui.last_x, ui.last_y);
            ui.dirty = true;
        }
    }
    if (ui.dirty) render();
}
