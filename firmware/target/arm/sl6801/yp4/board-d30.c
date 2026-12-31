/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The D30's board tables (board-sl6806.h) */
#include "config.h"
#include "button.h"
#include "button-target.h"
#include "sl6801.h"
#include "board-sl6806.h"
#include "i2c-sl6806.h"

#define W LCD_INIT_WAIT

/* NV3030B on a quad-SPI-style bus (Y4-F-0111) */
static const uint8_t lcd_init[] = {
    0xfd, 2, 0x06, 0x08,
    0x61, 2, 0x07, 0x04,
    0x62, 3, 0x00, 0x44, 0x40,
    0x63, 4, 0x41, 0x07, 0x12, 0x12,
    0x64, 1, 0x37,
    0x65, 3, 0x09, 0x10, 0x21,
    0x66, 3, 0x09, 0x10, 0x21,
    0x67, 2, 0x21, 0x40,
    0x68, 4, 0x9c, 0x30, 0x21, 0x27,
    0xb1, 3, 0x0f, 0x02, 0x02,
    0xb4, 1, 0x01,
    0xb5, 4, 0x02, 0x02, 0x0a, 0x14,
    0xb6, 5, 0x04, 0x01, 0x9f, 0x00, 0x02,
    0xdf, 1, 0x11,
    0xe2, 6, 0x23, 0x1d, 0x1e, 0x2f, 0x30, 0x3f,
    0xe5, 6, 0x3f, 0x30, 0x2f, 0x1e, 0x23, 0x22,
    0xe1, 2, 0x25, 0x6b,
    0xe4, 2, 0x6c, 0x25,
    0xe0, 8, 0x05, 0x05, 0x10, 0x0e, 0x10, 0x0f, 0x13, 0x18,
    0xe3, 8, 0x18, 0x13, 0x0f, 0x0f, 0x10, 0x09, 0x07, 0x05,
    0xe6, 2, 0x00, 0xff,
    0xe7, 6, 0x01, 0x04, 0x03, 0x03, 0x00, 0x12,
    0xe8, 3, 0x00, 0x50, 0x00,
    0xec, 1, 0x52,
    0xf1, 3, 0x01, 0x01, 0x02,
    0xf6, 4, 0x01, 0x30, 0x00, 0x00,
    0xfd, 2, 0xfa, 0xfc,
    0x3a, 1, 0x55,
    0x35, 1, 0x00,
    0x36, 1, 0x00,
    0x21, 0,
    0x11, 0 | W, 120,
    0x29, 0 | W, 50,
};

static const uint8_t lcd_pins[] = {
    PAD_LCD_0, PAD_LCD_1, PAD_LCD_2, PAD_LCD_3, PAD_LCD_4, PAD_LCD_5,
    PAD_LCD_6,
};

/* Channel 0 (Y4-F-0115): D, then C (volume down and up) */
static const struct sl6806_band ladder0[] = {   /* PAD_ADC0 */
    {512, BUTTON_VOL_DOWN}, {3680, BUTTON_VOL_UP},
};

const struct sl6806_board sl6806_board = {
    /* the panel: Y4-F-0111 */
    .lcd_clock_div = 10,
    .lcd_mode_bit0 = 1,
    .lcd_ctrl_bit2 = 0,
    .lcd_ctrl_bit6 = 1,
    .lcd_timing = 0x9999,
    .lcd_quad = 1,
    .lcd_row_offset = 12,       /* Y4-F-0025 */
    .lcd_n_pins = sizeof(lcd_pins),
    .lcd_pins = lcd_pins,
    .lcd_pin_cfg = 0x130,
    .lcd_reset_pin = PAD_LCD_RESET, /* high before any restart: the boot
                                     * loader reads it, low = restore
                                     * (Y4-F-0031) */
    .lcd_reset_ms = 20,
    .lcd_map_lo = 0xb0c432dbu,
    .lcd_map_hi = 0xbbbbbbbfu,
    .lcd_init = lcd_init,
    .lcd_init_len = sizeof(lcd_init),
    .lcd_start_after = 0,
    /* the list's own value (Y4-F-0214, by inference) */
    .lcd_madctl = 0x00,
    .lcd_id_cmd = 0,            /* none read (Y4-F-0214) */
    .lcd_dma = 1,
    .backlight_pwm = 3,         /* Y4-F-0215 */
    .backlight_pad = PIN_DESC(PAD_BACKLIGHT, 0x200),
    .backlight_unproven = 1,
    .n_ladder0 = sizeof(ladder0) / sizeof(ladder0[0]),
    .n_ladder9 = 0,
    .ladder0 = ladder0,
    .ladder9 = 0,
    .keys_init = d30_keys_init,
    .no_adc9 = 1,               /* channel 9's pad is the backlight's */
    .card_detect_pin = PAD_CARD_DETECT,
    .hp_detect_pin = PAD_HP_DETECT, /* its level with a plug is not measured */
    .detect_cfg = PAD_IN_PULLUP,
    .amp_pin = PAD_SPEAKER_AMP,
    .sd_power_pin = 0,          /* none (Y4-F-0216) */
    .out6_off = 1,              /* the tuner's and the camera's (Y4-F-0217) */
    .n_start_pins = 0,
    .start_pins = 0,
    .tuner_bus = I2C0_BASE,             /* Y4-F-0229; the camera's too */
    .tuner_block = CLK_GATE_ID_I2C0,
    .tuner_clock = CLOCK_I2C0,
    .tuner_pins = { PAD_TUNER_BUS_0, PAD_TUNER_BUS_1 },
    .tuner_pin_cfg = 0x118,
};
