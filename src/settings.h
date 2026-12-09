#pragma once
#include <stdbool.h>
#include <stdint.h>

// Small settings block kept in the last flash sector, survives power-off
// and re-flashing of the firmware.
#define SETTINGS_HOST_UNSET 0xFF

typedef struct {
    uint8_t host;          // kb_host_t or SETTINGS_HOST_UNSET
} settings_t;

void settings_load(settings_t *s);
void settings_save(const settings_t *s);
