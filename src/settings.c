#include "settings.h"

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

#define SETTINGS_MAGIC   0x54545331u    // "TTS1"
#define SETTINGS_OFFSET  (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)

typedef struct {
    uint32_t magic;
    settings_t data;
    uint32_t check;
} stored_t;

static uint32_t checksum(const settings_t *s) {
    const uint8_t *p = (const uint8_t *)s;
    uint32_t h = 2166136261u;                       // FNV-1a
    for (size_t i = 0; i < sizeof *s; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

void settings_load(settings_t *s) {
    const stored_t *st = (const stored_t *)(XIP_BASE + SETTINGS_OFFSET);
    if (st->magic == SETTINGS_MAGIC && st->check == checksum(&st->data)) {
        *s = st->data;
    } else {
        memset(s, 0, sizeof *s);
        s->host = SETTINGS_HOST_UNSET;
    }
}

void settings_save(const settings_t *s) {
    static uint8_t page[FLASH_PAGE_SIZE];
    stored_t st = {SETTINGS_MAGIC, *s, checksum(s)};
    memset(page, 0xFF, sizeof page);
    memcpy(page, &st, sizeof st);

    // ~50 ms with interrupts off; USB tolerates this
    uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, page, FLASH_PAGE_SIZE);
    restore_interrupts(irq);
}
