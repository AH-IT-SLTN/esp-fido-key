// FT3168 (V1) / CST820 (V2) capacitive touch, polled over I2C.
#include "touch.h"

#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define FT3168_ADDR  0x38
#define CST820_ADDR  0x15

static board_rev_t s_rev;

static bool i2c_probe(uint8_t addr) {
    uint8_t dummy;
    return i2c_read_timeout_us(I2C_BUS, addr, &dummy, 1, false, 2000) == 1;
}

static void wr(uint8_t addr, uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    i2c_write_timeout_us(I2C_BUS, addr, b, 2, false, 5000);
}

static bool rd(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len) {
    if (i2c_write_timeout_us(I2C_BUS, addr, &reg, 1, true, 5000) != 1) return false;
    return i2c_read_timeout_us(I2C_BUS, addr, buf, len, false, 5000) == (int)len;
}

board_rev_t touch_init(int forced) {
    i2c_init(I2C_BUS, 400 * 1000);
    gpio_set_function(PIN_I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_I2C_SDA);
    gpio_pull_up(PIN_I2C_SCL);

    gpio_init(PIN_TP_INT);
    gpio_set_dir(PIN_TP_INT, GPIO_IN);
    gpio_pull_up(PIN_TP_INT);

    gpio_init(PIN_TP_RST);
    gpio_set_dir(PIN_TP_RST, GPIO_OUT);
    gpio_put(PIN_TP_RST, 1); sleep_ms(20);
    gpio_put(PIN_TP_RST, 0); sleep_ms(20);
    gpio_put(PIN_TP_RST, 1); sleep_ms(100);

    if (forced == 1 || forced == 2) {
        s_rev = (board_rev_t)forced;
    } else if (i2c_probe(CST820_ADDR)) {
        s_rev = BOARD_V2;
    } else if (i2c_probe(FT3168_ADDR)) {
        s_rev = BOARD_V1;
    } else {
        printf("touch: no controller found, assuming V2\n");
        s_rev = BOARD_V2;
    }

    if (s_rev == BOARD_V2) {
        wr(CST820_ADDR, 0xFE, 0xFF);   // disable auto sleep
        wr(CST820_ADDR, 0x00, 0x00);   // normal work mode
        wr(CST820_ADDR, 0xFA, 0x60);   // report points
    } else {
        wr(FT3168_ADDR, 0xA5, 0x01);   // power mode as in vendor code
    }
    printf("touch: board revision V%d\n", s_rev);
    return s_rev;
}

bool touch_read(uint16_t *x, uint16_t *y) {
    uint8_t b[6];
    uint8_t n;
    uint16_t px, py;

    if (s_rev == BOARD_V2) {
        if (!rd(CST820_ADDR, 0x01, b, 6)) return false;
        n  = b[1] & 0x0F;
        px = (uint16_t)((b[2] & 0x0F) << 8) | b[3];
        py = (uint16_t)((b[4] & 0x0F) << 8) | b[5];
    } else {
        if (!rd(FT3168_ADDR, 0x02, b, 5)) return false;
        n  = b[0] & 0x0F;
        px = (uint16_t)((b[1] & 0x0F) << 8) | b[2];
        py = (uint16_t)((b[3] & 0x0F) << 8) | b[4];
    }
    if (n == 0) return false;
    if (px >= LCD_WIDTH)  px = LCD_WIDTH - 1;
    if (py >= LCD_HEIGHT) py = LCD_HEIGHT - 1;
    *x = px;
    *y = py;
    return true;
}
