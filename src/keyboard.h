#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "layouts.h"

void keyboard_init(kb_lang_t lang, bool swap_iso, uint16_t key_delay_ms);
void keyboard_set_host(kb_host_t host);
kb_host_t keyboard_get_host(void);
void keyboard_task(void);           // call often (runs the USB stack)
bool keyboard_connected(void);      // enumerated and not suspended

// Type a UTF-8 string. Blocks until finished (USB keeps being serviced).
// Returns the number of characters that could not be typed, -1 if no USB host.
int  keyboard_type(const char *utf8);
