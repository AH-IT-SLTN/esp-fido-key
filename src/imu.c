// QMI8658 accelerometer + gyroscope, polled over I2C.
#include "imu.h"

#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "board.h"
#include "macros_config.h"

#define REG_WHO_AM_I 0x00   // reads 0x05
#define REG_CTRL1    0x02
#define REG_CTRL2    0x03   // accel full scale + output data rate
#define REG_CTRL3    0x04   // gyro full scale + output data rate
#define REG_CTRL7    0x08   // sensor enable
#define REG_AX_L     0x35
#define REG_RESET    0x60

#define LSB_PER_G    8192.0f    // +-4 g
#define LSB_PER_DPS  64.0f      // +-512 deg/s

static uint8_t s_addr;

static bool wr(uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    return i2c_write_timeout_us(I2C_BUS, s_addr, b, 2, false, 5000) == 2;
}

static bool rd(uint8_t reg, uint8_t *buf, size_t len) {
    if (i2c_write_timeout_us(I2C_BUS, s_addr, &reg, 1, true, 5000) != 1) return false;
    return i2c_read_timeout_us(I2C_BUS, s_addr, buf, len, false, 5000) == (int)len;
}

bool imu_init(void) {
    static const uint8_t addrs[] = {IMU_I2C_ADDR, IMU_I2C_ADDR_ALT};
    for (unsigned i = 0; i < sizeof addrs; i++) {
        s_addr = addrs[i];
        uint8_t id = 0;
        if (rd(REG_WHO_AM_I, &id, 1) && id == 0x05) {
            wr(REG_RESET, 0xB0);
            sleep_ms(50);
            // configure, and check that it stuck (the chip may still be busy after the reset)
            bool ok = false;
            for (int t = 0; t < 10 && !ok; t++) {
                wr(REG_CTRL1, 0x40);    // register address auto-increment, little endian
                wr(REG_CTRL2, 0x16);    // accel +-4 g, ~125 Hz
                wr(REG_CTRL3, 0x56);    // gyro +-512 dps, ~112 Hz
                wr(REG_CTRL7, 0x03);    // accelerometer + gyro on
                uint8_t c2 = 0, c3 = 0, c7 = 0;
                ok = rd(REG_CTRL2, &c2, 1) && rd(REG_CTRL3, &c3, 1) && rd(REG_CTRL7, &c7, 1) &&
                     c2 == 0x16 && c3 == 0x56 && (c7 & 0x03) == 0x03;
                if (!ok) sleep_ms(20);
            }
            sleep_ms(30);
            printf("imu: QMI8658 at 0x%02X%s\n", s_addr, ok ? "" : " (config not confirmed)");
            return true;
        }
    }
    printf("imu: no QMI8658 found, PIN entry falls back to wheels\n");
    s_addr = 0;
    return false;
}

bool imu_present(void) { return s_addr != 0; }

bool imu_read(float a[3], float *cw_dps) {
    uint8_t b[12];                                  // AX..AZ, GX..GZ
    if (!s_addr || !rd(REG_AX_L, b, sizeof b)) return false;
    float raw[2];
    float z = 0;
    for (int i = 0; i < 3; i++) {
        float v = (float)(int16_t)(b[2 * i] | (b[2 * i + 1] << 8)) / LSB_PER_G;
        if (i < 2) raw[i] = v; else z = v;
    }
    // CFG_TILT_AXES: which sensor axis (0 = x, 1 = y) and sign gives panel x / y
    a[0] = CFG_TILT_X_SIGN * raw[CFG_TILT_X_AXIS];
    a[1] = CFG_TILT_Y_SIGN * raw[CFG_TILT_Y_AXIS];
    a[2] = z;
    // Rotation around the screen normal, clockwise as seen from the front.
    // Sign follows from the axis mapping (sensor on the back or the front).
    float gz = (float)(int16_t)(b[10] | (b[11] << 8)) / LSB_PER_DPS;
    if (cw_dps) *cw_dps = CFG_GYRO_CW_SIGN * gz;
    return true;
}
