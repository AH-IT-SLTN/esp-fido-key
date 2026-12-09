#include "layouts.h"

// HID usage IDs (USB HID Usage Tables, Keyboard page 0x07)
enum {
    K_A = 0x04, K_E = 0x08, K_L = 0x0F, K_M = 0x10, K_N = 0x11, K_Q = 0x14,
    K_Y = 0x1C, K_Z = 0x1D,
    K_1 = 0x1E, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0,
    K_ENTER = 0x28, K_ESC = 0x29, K_BKSP = 0x2A, K_TAB = 0x2B, K_SPACE = 0x2C,
    K_MINUS = 0x2D, K_EQUAL = 0x2E, K_LBRACKET = 0x2F, K_RBRACKET = 0x30,
    K_BACKSLASH = 0x31, K_NONUS_HASH = 0x32, K_SEMICOLON = 0x33, K_QUOTE = 0x34,
    K_GRAVE = 0x35, K_COMMA = 0x36, K_DOT = 0x37, K_SLASH = 0x38,
    K_NONUS_BSLASH = 0x64,
};

#define S MOD_LSHIFT
#define AG MOD_RALT
#define OPT MOD_LALT

static bool set(keystroke_t *o, uint8_t mod, uint8_t key, bool dead) {
    o->mod = mod; o->key = key; o->dead = dead;
    return true;
}

// Keys common to all layouts: control characters, letters, digits
static bool common(uint32_t c, bool qwertz, keystroke_t *o) {
    switch (c) {
    case '\n': return set(o, 0, K_ENTER, false);
    case '\t': return set(o, 0, K_TAB, false);
    case '\b': return set(o, 0, K_BKSP, false);
    case 0x1B: return set(o, 0, K_ESC, false);
    case ' ':  return set(o, 0, K_SPACE, false);
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
        bool upper = c <= 'Z';
        char l = (char)(upper ? c + 32 : c);
        uint8_t key = (uint8_t)(K_A + (l - 'a'));
        if (qwertz && l == 'y') key = K_Z;
        else if (qwertz && l == 'z') key = K_Y;
        return set(o, upper ? S : 0, key, false);
    }
    if (c >= '1' && c <= '9') return set(o, 0, (uint8_t)(K_1 + (c - '1')), false);
    if (c == '0') return set(o, 0, K_0, false);
    return false;
}

static bool us(uint32_t c, keystroke_t *o) {
    if (common(c, false, o)) return true;
    switch (c) {
    case '!': return set(o, S, K_1, false);
    case '@': return set(o, S, K_2, false);
    case '#': return set(o, S, K_3, false);
    case '$': return set(o, S, K_4, false);
    case '%': return set(o, S, K_5, false);
    case '^': return set(o, S, K_6, false);
    case '&': return set(o, S, K_7, false);
    case '*': return set(o, S, K_8, false);
    case '(': return set(o, S, K_9, false);
    case ')': return set(o, S, K_0, false);
    case '-': return set(o, 0, K_MINUS, false);
    case '_': return set(o, S, K_MINUS, false);
    case '=': return set(o, 0, K_EQUAL, false);
    case '+': return set(o, S, K_EQUAL, false);
    case '[': return set(o, 0, K_LBRACKET, false);
    case '{': return set(o, S, K_LBRACKET, false);
    case ']': return set(o, 0, K_RBRACKET, false);
    case '}': return set(o, S, K_RBRACKET, false);
    case '\\': return set(o, 0, K_BACKSLASH, false);
    case '|': return set(o, S, K_BACKSLASH, false);
    case ';': return set(o, 0, K_SEMICOLON, false);
    case ':': return set(o, S, K_SEMICOLON, false);
    case '\'': return set(o, 0, K_QUOTE, false);
    case '"': return set(o, S, K_QUOTE, false);
    case '`': return set(o, 0, K_GRAVE, false);
    case '~': return set(o, S, K_GRAVE, false);
    case ',': return set(o, 0, K_COMMA, false);
    case '<': return set(o, S, K_COMMA, false);
    case '.': return set(o, 0, K_DOT, false);
    case '>': return set(o, S, K_DOT, false);
    case '/': return set(o, 0, K_SLASH, false);
    case '?': return set(o, S, K_SLASH, false);
    }
    return false;
}

// Shared by DE (Linux/Windows) and DE-Mac
static bool de_base(uint32_t c, bool swap_iso, keystroke_t *o) {
    if (common(c, true, o)) return true;
    uint8_t k_caret = swap_iso ? K_NONUS_BSLASH : K_GRAVE;
    uint8_t k_less  = swap_iso ? K_GRAVE : K_NONUS_BSLASH;
    switch (c) {
    case '!':    return set(o, S, K_1, false);
    case '"':    return set(o, S, K_2, false);
    case 0x00A7: return set(o, S, K_3, false);       // §
    case '$':    return set(o, S, K_4, false);
    case '%':    return set(o, S, K_5, false);
    case '&':    return set(o, S, K_6, false);
    case '/':    return set(o, S, K_7, false);
    case '(':    return set(o, S, K_8, false);
    case ')':    return set(o, S, K_9, false);
    case '=':    return set(o, S, K_0, false);
    case 0x00DF: return set(o, 0, K_MINUS, false);   // ß
    case '?':    return set(o, S, K_MINUS, false);
    case 0x00B4: return set(o, 0, K_EQUAL, true);    // ´ (dead)
    case '`':    return set(o, S, K_EQUAL, true);    // ` (dead)
    case 0x00FC: return set(o, 0, K_LBRACKET, false); // ü
    case 0x00DC: return set(o, S, K_LBRACKET, false); // Ü
    case '+':    return set(o, 0, K_RBRACKET, false);
    case '*':    return set(o, S, K_RBRACKET, false);
    case '#':    return set(o, 0, K_NONUS_HASH, false);
    case '\'':   return set(o, S, K_NONUS_HASH, false);
    case 0x00F6: return set(o, 0, K_SEMICOLON, false); // ö
    case 0x00D6: return set(o, S, K_SEMICOLON, false); // Ö
    case 0x00E4: return set(o, 0, K_QUOTE, false);     // ä
    case 0x00C4: return set(o, S, K_QUOTE, false);     // Ä
    case '^':    return set(o, 0, k_caret, true);      // ^ (dead)
    case 0x00B0: return set(o, S, k_caret, false);     // °
    case '<':    return set(o, 0, k_less, false);
    case '>':    return set(o, S, k_less, false);
    case ',':    return set(o, 0, K_COMMA, false);
    case ';':    return set(o, S, K_COMMA, false);
    case '.':    return set(o, 0, K_DOT, false);
    case ':':    return set(o, S, K_DOT, false);
    case '-':    return set(o, 0, K_SLASH, false);
    case '_':    return set(o, S, K_SLASH, false);
    }
    return false;
}

static bool de(uint32_t c, keystroke_t *o) {
    if (de_base(c, false, o)) return true;
    switch (c) {                                       // AltGr layer
    case '@':    return set(o, AG, K_Q, false);
    case 0x20AC: return set(o, AG, K_E, false);        // €
    case 0x00B5: return set(o, AG, K_M, false);        // µ
    case 0x00B2: return set(o, AG, K_2, false);        // ²
    case 0x00B3: return set(o, AG, K_3, false);        // ³
    case '{':    return set(o, AG, K_7, false);
    case '[':    return set(o, AG, K_8, false);
    case ']':    return set(o, AG, K_9, false);
    case '}':    return set(o, AG, K_0, false);
    case '\\':   return set(o, AG, K_MINUS, false);
    case '~':    return set(o, AG, K_RBRACKET, false);
    case '|':    return set(o, AG, K_NONUS_BSLASH, false);
    }
    return false;
}

static bool de_mac(uint32_t c, bool swap_iso, keystroke_t *o) {
    if (de_base(c, swap_iso, o)) return true;
    switch (c) {                                       // Option layer
    case '@':    return set(o, OPT, K_L, false);
    case 0x20AC: return set(o, OPT, K_E, false);       // €
    case 0x00B5: return set(o, OPT, K_M, false);       // µ
    case '[':    return set(o, OPT, K_5, false);
    case ']':    return set(o, OPT, K_6, false);
    case '|':    return set(o, OPT, K_7, false);
    case '{':    return set(o, OPT, K_8, false);
    case '}':    return set(o, OPT, K_9, false);
    case '\\':   return set(o, OPT | S, K_7, false);
    case '~':    return set(o, OPT, K_N, true);        // ~ (dead)
    }
    return false;
}

bool layout_lookup(kb_lang_t lang, kb_host_t host, bool swap_iso, uint32_t cp, keystroke_t *out) {
    if (lang == LANG_DE)
        return host == HOST_APPLE ? de_mac(cp, swap_iso, out) : de(cp, out);
    return us(cp, out);
}
