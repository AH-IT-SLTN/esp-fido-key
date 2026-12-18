#pragma once
// Pin map of the Waveshare RP2350-Touch-AMOLED-1.8
// (taken from Waveshare's official Pico SDK examples)

// AMOLED, QSPI driven by PIO
#define PIN_LCD_CS      9
#define PIN_LCD_SCLK    10
#define PIN_LCD_D0      11   // D0..D3 = GPIO 11..14
#define PIN_LCD_RST     15
#define PIN_LCD_PWR_EN  17

// Shared I2C bus (touch, IMU, RTC, PMIC)
#define I2C_BUS         i2c1
#define PIN_I2C_SDA     6
#define PIN_I2C_SCL     7

// Touch controller
#define PIN_TP_INT      4
#define PIN_TP_RST      5

// PWR key (next to BOOT): goes to the AXP2101 PWRON pin and, through a
// BSS138 level shifter with a 10K pull-up, to this GPIO. Low = pressed.
#define PIN_KEY         18

// QMI8658 IMU (address depends on the SA0 strap, both are tried)
#define IMU_I2C_ADDR     0x6B
#define IMU_I2C_ADDR_ALT 0x6A

#define LCD_WIDTH       368
#define LCD_HEIGHT      448

// Board revisions
//  V1: SH8601 display  + FT3168 touch (I2C 0x38)
//  V2: CO5300 display  + CST820 touch (I2C 0x15)
typedef enum { BOARD_V1 = 1, BOARD_V2 = 2 } board_rev_t;
