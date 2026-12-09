// SH8601 (V1) / CO5300 (V2) AMOLED driver over PIO-QSPI.
// Init sequences and command framing follow Waveshare's reference code.
#include "display.h"

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "qspi.pio.h"

uint16_t display_fb[LCD_WIDTH * LCD_HEIGHT];

static PIO s_pio = pio0;
static uint s_sm;
static int s_dma;
static board_rev_t s_rev;
static uint16_t s_xoff;   // column offset of the visible area

// --- low level -------------------------------------------------------------

static inline void put4(uint8_t v) {
    pio_sm_put_blocking(s_pio, s_sm, (uint32_t)v << 24);
}

// One byte in single-line SPI mode: one bit per nibble on D0, MSB first.
static void put1(uint8_t v) {
    for (int i = 3; i >= 0; i--) {
        uint8_t hi = (v >> (2 * i + 1)) & 1;
        uint8_t lo = (v >> (2 * i)) & 1;
        put4((uint8_t)((hi << 4) | lo));
    }
}

// Wait until the state machine has shifted out everything.
static void wait_idle(void) {
    uint32_t stall = 1u << (PIO_FDEBUG_TXSTALL_LSB + s_sm);
    s_pio->fdebug = stall;
    while (!(s_pio->fdebug & stall)) tight_loop_contents();
}

static inline void cs(bool active) {
    gpio_put(PIN_LCD_CS, !active);
}

static void lcd_cmd(uint8_t reg, const uint8_t *data, size_t len) {
    cs(true);
    put1(0x02);           // write register, 1-line
    put1(0x00);
    put1(reg);
    put1(0x00);
    for (size_t i = 0; i < len; i++) put1(data[i]);
    wait_idle();
    cs(false);
}

#define CMD0(r)        lcd_cmd((r), NULL, 0)
#define CMDN(r, ...)   do { static const uint8_t d_[] = {__VA_ARGS__}; lcd_cmd((r), d_, sizeof d_); } while (0)

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    x0 += s_xoff;
    x1 += s_xoff;
    uint8_t ca[4] = {x0 >> 8, x0 & 0xFF, x1 >> 8, x1 & 0xFF};
    uint8_t ra[4] = {y0 >> 8, y0 & 0xFF, y1 >> 8, y1 & 0xFF};
    lcd_cmd(0x2A, ca, 4);
    lcd_cmd(0x2B, ra, 4);
}

// --- public ----------------------------------------------------------------

void display_init(board_rev_t rev) {
    s_rev = rev;
    s_xoff = (rev == BOARD_V2) ? 16 : 0;

    gpio_init(PIN_LCD_CS);
    gpio_set_dir(PIN_LCD_CS, GPIO_OUT);
    gpio_put(PIN_LCD_CS, 1);

    gpio_init(PIN_LCD_PWR_EN);
    gpio_set_dir(PIN_LCD_PWR_EN, GPIO_OUT);
    gpio_put(PIN_LCD_PWR_EN, 1);

    gpio_init(PIN_LCD_RST);
    gpio_set_dir(PIN_LCD_RST, GPIO_OUT);

    s_sm = pio_claim_unused_sm(s_pio, true);
    uint offset = pio_add_program(s_pio, &qspi_out_program);
    // clk_sys 150 MHz, 2 instructions per nibble -> SCLK 37.5 MHz
    qspi_out_program_init(s_pio, s_sm, offset, PIN_LCD_SCLK, PIN_LCD_D0, 2.0f);

    s_dma = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(s_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(s_pio, s_sm, true));
    dma_channel_configure(s_dma, &c, &s_pio->txf[s_sm], NULL, 0, false);

    // hardware reset
    gpio_put(PIN_LCD_RST, 1); sleep_ms(50);
    gpio_put(PIN_LCD_RST, 0); sleep_ms(50);
    gpio_put(PIN_LCD_RST, 1); sleep_ms(300);

    if (rev == BOARD_V2) {          // CO5300
        CMD0(0x11); sleep_ms(120);  // sleep out
        CMDN(0xC4, 0x80);
        CMDN(0x44, 0x01, 0xD7);
        CMDN(0x35, 0x00);           // TE on
        CMDN(0x53, 0x20);
        sleep_ms(10);
        CMD0(0x29); sleep_ms(10);   // display on
        CMDN(0x51, 0x00);           // brightness 0 until first frame
        CMD0(0x20);                 // inversion off
        CMDN(0x36, 0x00);           // MADCTL
        CMDN(0x3A, 0x05);           // 16 bpp
    } else {                        // SH8601
        CMD0(0x11); sleep_ms(120);
        CMDN(0x44, 0x01, 0xC5);
        CMDN(0x35, 0x00);
        CMDN(0x3A, 0x55);
        CMDN(0xC4, 0x80);
        CMDN(0x53, 0x20);
        CMDN(0x51, 0x00);
        CMD0(0x29); sleep_ms(10);
    }
}

void display_set_brightness(uint8_t percent) {
    if (percent > 100) percent = 100;
    uint8_t v = (uint8_t)(percent * 255 / 100);
    lcd_cmd(0x51, &v, 1);
}

void display_power(bool on) {
    if (on) { CMD0(0x11); sleep_ms(120); CMD0(0x29); }
    else    { CMD0(0x28); CMD0(0x10); sleep_ms(5); }
}

void display_flush(void) {
    set_window(0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1);
    cs(true);
    put1(0x32);           // write pixels, 4-line
    put1(0x00);
    put1(0x2C);           // RAMWR
    put1(0x00);
    dma_channel_set_read_addr(s_dma, display_fb, false);
    dma_channel_set_trans_count(s_dma, sizeof display_fb, true);
    dma_channel_wait_for_finish_blocking(s_dma);
    wait_idle();
    cs(false);
}
