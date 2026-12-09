#pragma once
#include <stdbool.h>
#include <stdint.h>

// The device sends HID key *positions*; the host turns them into characters
// using its active keyboard layout. Two things must therefore match the host:
//   - the language layout (US / German)              -> config file
//   - the host family, because Apple puts symbols such
//     as @ { } [ ] on Option, PCs on AltGr             -> chosen on the device
typedef enum {
    LANG_US = 0,        // US QWERTY
    LANG_DE,            // German QWERTZ
} kb_lang_t;

typedef enum {
    HOST_PC = 0,        // Linux, Windows, ChromeOS, Android
    HOST_APPLE = 1,     // macOS, iOS, iPadOS
} kb_host_t;

#define MOD_LCTRL   0x01
#define MOD_LSHIFT  0x02
#define MOD_LALT    0x04   // Option on macOS / iOS
#define MOD_RALT    0x40   // AltGr on Linux / Windows

typedef struct {
    uint8_t mod;
    uint8_t key;        // HID usage ID
    bool    dead;       // dead key: needs a following space
} keystroke_t;

// Does the result of this language depend on the host family?
static inline bool layout_host_specific(kb_lang_t lang) { return lang != LANG_US; }

// Map a Unicode code point to a keystroke. Returns false if not typeable.
// swap_iso (Apple only): swap the keys left of "1" and right of left-shift
// (some Macs detect the device as ANSI and swap ^ and <).
bool layout_lookup(kb_lang_t lang, kb_host_t host, bool swap_iso, uint32_t cp, keystroke_t *out);
