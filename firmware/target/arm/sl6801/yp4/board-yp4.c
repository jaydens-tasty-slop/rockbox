/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The YP4's board tables (board-sl6806.h) */
#include "config.h"
#include "button.h"
#include "button-target.h"
#include "sl6801.h"
#include "board-sl6806.h"
#include "i2c-sl6806.h"

#define W LCD_INIT_WAIT

/* GC9307 (Y4-F-0026, Y4-F-0092) */
static const uint8_t lcd_init[] = {
    0xfe, 0,  0xef, 0,
    0x36, 1, 0x48,  0x3a, 1, 0x05,
    0x84, 1, 0x40,  0x86, 1, 0x98,  0x89, 1, 0x13,
    0x8b, 1, 0x80,  0x8d, 1, 0x33,  0x8e, 1, 0x0f,
    0xb6, 3, 0x00, 0x00, 0x24,
    0xe8, 2, 0x13, 0x00,
    0xec, 3, 0x33, 0x00, 0xf0,
    0xff, 1, 0x62,
    0x99, 1, 0x3e,  0x9d, 1, 0x4b,  0x98, 1, 0x3e,  0x9c, 1, 0x4b,
    0xc3, 1, 0x2a,  0xc4, 1, 0x14,  0xc9, 1, 0x34,
    0xf0, 6, 0x1d, 0x21, 0x0c, 0x0b, 0x06, 0x43,
    0xf1, 6, 0x56, 0x78, 0x94, 0x2c, 0x2d, 0xaf,
    0xf2, 6, 0x1d, 0x21, 0x0c, 0x0b, 0x06, 0x43,
    0xf3, 6, 0x56, 0x78, 0x94, 0x2c, 0x2d, 0xaf,
    0x2a, 4, 0x00, 0x00, 0x00, 0xef,
    0x2b, 4, 0x00, 0x00, 0x01, 0x27,
    0x2c, 0,
    0x44, 2, 0x00, 0x0a,
    0x11, 0 | W, 120,
    0x29, 0,
};

static const uint8_t lcd_pins[] = {
    PAD_LCD_0, PAD_LCD_1, PAD_LCD_2, PAD_LCD_3,
};

/* Stock's thresholds (Y4-F-0029), 12-bit samples. TODO(yp4): which
 * physical key each band is (inference: A = M, B = Back, C = Up, D =
 * Down); the key session decides. */
static const struct sl6806_band ladder0[] = {   /* PAD_ADC0 */
    {1000, BUTTON_MENU}, {2800, BUTTON_BACK}, {3900, BUTTON_UP},
};
static const struct sl6806_band ladder9[] = {   /* PAD_ADC9 */
    {800, BUTTON_DOWN}, {2800, BUTTON_LEFT}, {3900, BUTTON_RIGHT},
};

const struct sl6806_board sl6806_board = {
    /* the panel: Y4-F-0026, Y4-F-0092 */
    .lcd_clock_div = 3,
    .lcd_mode_bit0 = 1,
    .lcd_ctrl_bit2 = 0,
    .lcd_n_pins = sizeof(lcd_pins),
    .lcd_pins = lcd_pins,
    .lcd_pin_cfg = 0x3b0,
    .lcd_reset_pin = PAD_LCD_RESET,
    .lcd_reset_ms = 10,
    .lcd_map_lo = 0xbbbbbbbdu,
    .lcd_map_hi = 0xbbbbc1b0u,
    .lcd_init = lcd_init,
    .lcd_init_len = sizeof(lcd_init),
    .lcd_start_after = 1,
    .lcd_dma = 1,
    .lcd_madctl = 0x48,
    .lcd_id_cmd = 0xdc,
    .backlight_pwm = 0,
    .backlight_pad = PIN_DESC(PAD_BACKLIGHT, 0x200),    /* Y4-F-0027 */
    .n_ladder0 = sizeof(ladder0) / sizeof(ladder0[0]),
    .n_ladder9 = sizeof(ladder9) / sizeof(ladder9[0]),
    .ladder0 = ladder0,
    .ladder9 = ladder9,
    .card_detect_pin = PAD_CARD_DETECT,
    .hp_detect_pin = PAD_HP_DETECT,
    .detect_cfg = 0x000,
    .amp_pin = PAD_SPEAKER_AMP,
    .tuner_bus = I2C1_BASE,             /* Y4-F-0229 */
    .tuner_block = CLK_GATE_ID_I2C1,
    .tuner_clock = CLOCK_I2C1,
    .tuner_pins = { PAD_TUNER_BUS_0, PAD_TUNER_BUS_1 },
    .tuner_pin_cfg = 0x298,
};
