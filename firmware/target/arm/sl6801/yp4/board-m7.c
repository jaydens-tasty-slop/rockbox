/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The M7's board tables (board-sl6806.h) */
#include "config.h"
#include "button.h"
#include "button-target.h"
#include "sl6801.h"
#include "board-sl6806.h"
#include "i2c-sl6806.h"

#define W LCD_INIT_WAIT

/* ST7735S on an 8-bit bus (Y4-F-0105): the list ends with a second 11,
 * with no wait */
static const uint8_t lcd_init[] = {
    0x11, 0 | W, 120,
    0xb1, 3, 0x05, 0x3c, 0x3c,
    0xb4, 1, 0x02,
    0xb4, 1, 0x03,
    0xc0, 3, 0x28, 0x08, 0x84,
    0xc1, 1, 0xc0,
    0xc2, 2, 0x0d, 0x00,
    0xc3, 2, 0x8d, 0x2a,
    0xc4, 2, 0x8d, 0xee,
    0xc5, 1, 0x16,
    0xe0, 16, 0x04, 0x22, 0x07, 0x0a, 0x2e, 0x30, 0x25, 0x2a,
              0x28, 0x26, 0x2e, 0x3a, 0x00, 0x01, 0x03, 0x13,
    0xe1, 16, 0x04, 0x16, 0x06, 0x0d, 0x2d, 0x26, 0x23, 0x27,
              0x27, 0x25, 0x2d, 0x3b, 0x00, 0x01, 0x04, 0x13,
    0x3a, 1, 0x05,
    0x29, 0,
    0x36, 1, 0xc8,
    0x2a, 4, 0x00, 0x00, 0x00, 0x7f,
    0x2b, 4, 0x00, 0x00, 0x00, 0x9f,
    0x2c, 0,
    0x11, 0,
};

static const uint8_t lcd_pins[] = {
    PAD_LCD_0, PAD_LCD_1, PAD_LCD_2, PAD_LCD_3, PAD_LCD_4, PAD_LCD_5,
    PAD_LCD_6, PAD_LCD_7, PAD_LCD_8, PAD_LCD_9, PAD_LCD_10, PAD_LCD_11,
};

/* Channel 0 (Y4-F-0109): D, then C (volume down and up, Y4-F-0115).
 * TODO(m7): its own keypad; the YP3's keys for now. */
static const struct sl6806_band ladder0[] = {   /* PAD_ADC0 */
    {800, BUTTON_DOWN}, {3100, BUTTON_UP},
};

/* Set at every start: the key light off (Y4-F-0185, Y4-F-0193), the card's
 * supply on (Y4-F-0191): without it the card never answers CMD8 */
static const uint32_t start_pins[] = {
    PIN_DESC(PAD_KEY_LIGHT, PAD_OUT_LOW),
    PIN_DESC(PAD_SD_POWER, PAD_OUT_HIGH),
};

const struct sl6806_board sl6806_board = {
    /* the panel: Y4-F-0105 */
    .lcd_clock_div = 8,
    .lcd_mode_bit0 = 0,
    .lcd_ctrl_bit2 = 1,
    .lcd_n_pins = sizeof(lcd_pins),
    .lcd_pins = lcd_pins,
    .lcd_pin_cfg = 0x3b0,
    .lcd_reset_pin = PAD_LCD_RESET,
    .lcd_reset_ms = 10,
    .lcd_map_lo = 0xba987654u,
    .lcd_map_hi = 0xbbbb21f0u,
    .lcd_init = lcd_init,
    .lcd_init_len = sizeof(lcd_init),
    .lcd_start_after = 0,
    .lcd_madctl = 0xc8,
    .lcd_id_cmd = 0,            /* none read (Y4-F-0105) */
    .lcd_dma = 1,               /* the YP4's frame path (Y4-F-0105): PIO
                                 * frames took 66 ms of the UI thread */
    .backlight_pwm = 0,
    .backlight_pad = PIN_DESC(PAD_BACKLIGHT, 0x200),    /* Y4-F-0027 */
    .n_ladder0 = sizeof(ladder0) / sizeof(ladder0[0]),
    .n_ladder9 = 0,
    .ladder0 = ladder0,
    .ladder9 = 0,
    .card_detect_pin = PAD_CARD_DETECT,
    .hp_detect_pin = PAD_HP_DETECT,
    .detect_cfg = 0x000,
    .amp_pin = PAD_SPEAKER_AMP,
    .keys_init = m7_touchkeys_init,     /* Y4-F-0108, Y4-F-0137 */
    .keys_read = m7_touchkeys_read,
    .sd_power_pin = PAD_SD_POWER,
    .n_start_pins = sizeof(start_pins) / sizeof(start_pins[0]),
    .start_pins = start_pins,
    .tuner_bus = I2C1_BASE,             /* Y4-F-0229 */
    .tuner_block = CLK_GATE_ID_I2C1,
    .tuner_clock = CLOCK_I2C1,
    .tuner_pins = { PAD_TUNER_BUS_0, PAD_TUNER_BUS_1 },
    .tuner_pin_cfg = 0x298,
};
