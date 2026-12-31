/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What differs between the SL6806 boards at run time: one table each,
 * board-yp4.c, board-m7.c or board-d30.c (firmware/SOURCES takes the
 * target's). The constants the link needs are in the board's config (yp4.h,
 * m7.h, d30.h), the pads and their owners in pads-sl6806.h.
 *
 * Not from a datasheet or a schematic (there are none): the tables' values
 * come from the facts named beside them or from measurement. */
#ifndef BOARD_SL6806_H
#define BOARD_SL6806_H

#include <stdbool.h>
#include <stdint.h>
#include "pads-sl6806.h"

/* A panel init list: command, parameter count, the parameters. A count
 * with LCD_INIT_WAIT set is followed by a wait in ms, after the
 * parameters. */
#define LCD_INIT_WAIT 0x80u

/* An ADC key ladder band: a sample below `below` (and at or above the
 * previous band's) gives `buttons`; at or above the last band, no key. */
struct sl6806_band {
    uint16_t below;
    uint16_t buttons;
};

struct sl6806_board {
    /* the panel and its controller's open (lcd-yp4.c) */
    uint8_t lcd_clock_div;      /* bus clock: source 8 divided by this */
    uint8_t lcd_mode_bit0;      /* +0x08 bit 0 */
    uint8_t lcd_ctrl_bit2;      /* +0x04 bit 2 */
    uint8_t lcd_ctrl_bit6;      /* +0x04 bit 6 */
    uint16_t lcd_timing;        /* +0x00 bits 15:0 */
    uint8_t lcd_quad;           /* a quad-SPI-style bus: each command in a
                                 * 4-byte header (Y4-F-0111) */
    uint8_t lcd_row_offset;     /* the panel row of row 0 */
    uint8_t lcd_n_pins;
    const uint8_t *lcd_pins;    /* to the bus, in this order */
    uint16_t lcd_pin_cfg;       /* their cfg */
    uint8_t lcd_reset_pin;
    uint8_t lcd_reset_ms;       /* the reset pulse */
    uint32_t lcd_map_lo, lcd_map_hi;    /* the signal map, +0x40 and +0x44 */
    const uint8_t *lcd_init;
    uint16_t lcd_init_len;
    uint8_t lcd_start_after;    /* a 2C after the list */
    uint8_t lcd_madctl;         /* 36 after the list */
    uint8_t lcd_id_cmd;         /* the ID read's command; 0: none */
    uint8_t lcd_dma;            /* frames by general DMA (Y4-F-0148); 0: PIO */
    /* the backlight (backlight-yp4.c): its PWM channel and that channel's
     * pin descriptor */
    uint8_t backlight_pwm;
    uint32_t backlight_pad;
    uint8_t backlight_unproven; /* not yet lit on hardware: dev builds leave
                                 * the pin alone without "lit" */
    /* the keys on ADC channels 0 and 9 (button-yp4.c); n = 0: none */
    uint8_t n_ladder0, n_ladder9;
    const struct sl6806_band *ladder0, *ladder9;
    uint8_t no_adc9;            /* leave channel 9 and its pin 32 alone */
    /* the card and headphone detects, inputs, 0 = present (sd-yp3.c,
     * pcm-yp4.c), in pins 32..63 */
    uint8_t card_detect_pin, hp_detect_pin;
    uint16_t detect_cfg;        /* their pads' cfg after dev reads of them */
    uint8_t amp_pin;            /* the speaker amplifier, an output kept low:
                                 * off (pcm-yp4.c) */
    /* other keys, or NULL: init once (thread context), read from the
     * button tick (no waiting) */
    void (*keys_init)(void);
    uint32_t (*keys_read)(void);
    /* the card's supply enable, an output high for on (sd-yp3.c), set on
     * by start_pins; 0: none known */
    uint8_t sd_power_pin;
    uint8_t out6_off;           /* PMU output 6 set but off (pmu-setup-yp4.c) */
    /* the tuner's I2C bus: controller, block, clock, pads and their cfg
     * (Y4-F-0229; fmradio-i2c-yp4.c) */
    uint32_t tuner_bus;
    uint8_t tuner_block, tuner_clock;
    uint8_t tuner_pins[2];
    uint16_t tuner_pin_cfg;
    /* pads set at every start, before the drivers: ROM pin descriptors */
    uint8_t n_start_pins;
    const uint32_t *start_pins;
};

/* The M7's touch keys (touchkeys-m7.c) */
void m7_touchkeys_init(void);
uint32_t m7_touchkeys_read(void);

/* The D30's detect pins (detect-d30.c), then its touchscreen */
void d30_keys_init(void);
/* The D30's touchscreen (touch-d30.c): the open; the button tick's part */
void d30_touch_init(void);
int d30_touch_buttons(int *data);

/* The panel did not come up, or a transfer to it failed (lcd-yp4.c) */
bool yp4_lcd_failed(void);

extern const struct sl6806_board sl6806_board;

#ifdef YP3_DEV
/* TODO(cleanup): dev "norstress" (nor-yp4.c) */
void yp4_dev_nor_stress(int passes, int div);
#endif

#endif
