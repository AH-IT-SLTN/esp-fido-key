#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "layouts.h"

// All strings (names, labels, texts) live in one blob, NUL-terminated,
// referenced by byte offset. With a PIN the blob is encrypted.
typedef struct {
    uint32_t label;        // offset of the button label
    uint32_t text;         // offset of the text to type
} macro_entry_t;

typedef struct {
    uint32_t name;         // offset of the subject name
    uint16_t color;        // RGB565
    uint16_t first;        // index of first entry in cfg_entries
    uint16_t count;
} macro_subject_t;
