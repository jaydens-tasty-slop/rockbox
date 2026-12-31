/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pads of the SL6806 boards: every pad our code sets up, by name, with
 * the one part of the code that owns it. X(name, pin, owner); pin = bank *
 * 32 + bit, as in the ROM's pin descriptor (PIN_DESC, sl6801.h). A pad
 * listed twice or an owner not in the list below fails the build. Bank 0's
 * pads 0-5 are the NOR flash's (sl6801.h, NOR_PAD_MUX).
 *
 * Not from a schematic (there is none): each pad comes from the fact named
 * beside it or from a measurement on the player; the names are ours. */
#ifndef PADS_SL6806_H
#define PADS_SL6806_H

#include "config.h"
#include "sl6801.h"

enum sl6806_pad_owner {
    PAD_OWNER_LCD,              /* lcd-yp4.c */
    PAD_OWNER_BACKLIGHT,        /* backlight-yp4.c, the M7's key light too */
    PAD_OWNER_KEYS,             /* adc-yp4.c, touchkeys-m7.c */
    PAD_OWNER_TOUCH,            /* touch-d30.c */
    PAD_OWNER_SD,               /* sd-yp3.c */
    PAD_OWNER_USB,              /* usb-board-yp3.c */
    PAD_OWNER_AUDIO,            /* pcm-yp4.c, capture-hw-yp4.h */
    PAD_OWNER_TUNER,            /* fmradio-i2c-yp4.c */
    PAD_OWNER_POWER,            /* pmu-setup-yp4.c, poweroff-yp4.c */
};

/* The same on every board */
#define SL6806_PADS(X) \
    X(PAD_ADC0,           41, KEYS)     /* ADC channel 0: Y4-F-0029, 0115 */ \
    X(PAD_USB_0,          42, USB)      /* the data pair: Y4-F-0013 */ \
    X(PAD_USB_1,          43, USB) \
    X(PAD_TUNER_AUDIO_0,  62, AUDIO)    /* Y4-F-0229, 0231 */ \
    X(PAD_TUNER_AUDIO_1,  63, AUDIO) \
    X(PAD_TUNER_AUDIO_2,  53, AUDIO) \
    X(PAD_TUNER_AUDIO_3,  51, AUDIO) \
    X(PAD_AUDIO_52,       52, AUDIO)    /* role unknown: Y4-F-0130, 0216 */ \
    X(PAD_PMU_0,          64, POWER)    /* the PMU interface: Y4-F-0021 */ \
    X(PAD_PMU_1,          65, POWER) \
    X(PAD_OFF_69,         69, POWER)    /* set at power-off: Y4-F-0124 */ \
    X(PAD_SD_0,          100, SD)       /* in the order they are set: */ \
    X(PAD_SD_1,          101, SD)       /* Y4-F-0060, 0180, 0213 */ \
    X(PAD_SD_2,           97, SD) \
    X(PAD_SD_3,           98, SD) \
    X(PAD_SD_4,           99, SD) \
    X(PAD_SD_5,          102, SD) \
    X(PAD_TUNER_REFCLK,  162, TUNER)    /* Y4-F-0229 */

#if defined(M7_SL6806)
#define SL6806_BOARD_PADS(X) \
    X(PAD_ADC9, SL6806_ADC9_PIN, KEYS)     /* ADC channel 9: no key here */ \
    X(PAD_BACKLIGHT,      35, BACKLIGHT)    /* Y4-F-0027 */ \
    X(PAD_SD_POWER,       36, SD)       /* the card's supply: Y4-F-0198 */ \
    X(PAD_HP_DETECT,      37, AUDIO)    /* Y4-F-0135 */ \
    X(PAD_CARD_DETECT,    38, SD)       /* Y4-F-0135 */ \
    X(PAD_SPEAKER_AMP,    96, AUDIO)    /* Y4-F-0133 */ \
    X(PAD_LCD_0,         128, LCD)      /* 8 data and 4 control lines, */ \
    X(PAD_LCD_1,         129, LCD)      /* which is which not shown: */ \
    X(PAD_LCD_2,         130, LCD)      /* Y4-F-0105 */ \
    X(PAD_LCD_3,         131, LCD) \
    X(PAD_LCD_4,         132, LCD) \
    X(PAD_LCD_5,         133, LCD) \
    X(PAD_LCD_6,         134, LCD) \
    X(PAD_LCD_7,         135, LCD) \
    X(PAD_LCD_8,         136, LCD) \
    X(PAD_LCD_9,         137, LCD) \
    X(PAD_LCD_10,        138, LCD) \
    X(PAD_LCD_11,        139, LCD) \
    X(PAD_LCD_RESET,     143, LCD)      /* Y4-F-0105 */ \
    X(PAD_TOUCHKEYS_0,   141, KEYS)     /* I2C bus 0: Y4-F-0108 */ \
    X(PAD_TOUCHKEYS_1,   140, KEYS) \
    X(PAD_KEY_LIGHT,     142, BACKLIGHT)    /* Y4-F-0185, 0193 */ \
    X(PAD_TUNER_BUS_0,   161, TUNER)    /* I2C bus 1: Y4-F-0229 */ \
    X(PAD_TUNER_BUS_1,   160, TUNER)
#elif defined(D30_SL6806)
/* Not listed, so not ours to set: 45, the touch part's interrupt line
 * (Y4-F-0202); 96, 128..139, 142 and 143, the camera's (Y4-F-0204, 0216). */
#define SL6806_BOARD_PADS(X) \
    X(PAD_BACKLIGHT,      32, BACKLIGHT)    /* Y4-F-0215; ADC channel 9 leaves it alone */ \
    X(PAD_LCD_0,          33, LCD)      /* Y4-F-0111 */ \
    X(PAD_LCD_1,          34, LCD) \
    X(PAD_LCD_2,          35, LCD) \
    X(PAD_LCD_3,          36, LCD) \
    X(PAD_LCD_4,          37, LCD) \
    X(PAD_LCD_5,          38, LCD) \
    X(PAD_LCD_6,          40, LCD) \
    X(PAD_LCD_RESET,      39, LCD)      /* Y4-F-0111, 0031 */ \
    X(PAD_HP_DETECT,      44, AUDIO)    /* Y4-F-0216 */ \
    X(PAD_CARD_DETECT,    49, SD)       /* Y4-F-0216 */ \
    X(PAD_TOUCH_BUS_0,    46, TOUCH)    /* I2C bus 1: Y4-F-0202 */ \
    X(PAD_TOUCH_BUS_1,    47, TOUCH) \
    X(PAD_TOUCH_RESET,    48, TOUCH)    /* Y4-F-0202, 0218 */ \
    X(PAD_TUNER_BUS_0,   141, TUNER)    /* I2C bus 0, the camera's too: */ \
    X(PAD_TUNER_BUS_1,   140, TUNER)    /* Y4-F-0229 */ \
    X(PAD_SPEAKER_AMP,   161, AUDIO)    /* Y4-F-0216 */
#else   /* YP4 */
#define SL6806_BOARD_PADS(X) \
    X(PAD_ADC9, SL6806_ADC9_PIN, KEYS)     /* ADC channel 9: Y4-F-0029 */ \
    X(PAD_BACKLIGHT,      35, BACKLIGHT)    /* Y4-F-0027 */ \
    X(PAD_HP_DETECT,      37, AUDIO)    /* Y4-F-0135 */ \
    X(PAD_CARD_DETECT,    38, SD)       /* Y4-F-0135 */ \
    X(PAD_SPEAKER_AMP,    96, AUDIO)    /* Y4-F-0133 */ \
    X(PAD_LCD_0,         128, LCD)      /* Y4-F-0026 */ \
    X(PAD_LCD_1,         136, LCD) \
    X(PAD_LCD_2,         138, LCD) \
    X(PAD_LCD_3,         139, LCD) \
    X(PAD_LCD_RESET,     143, LCD)      /* Y4-F-0026 */ \
    X(PAD_TUNER_BUS_0,   161, TUNER)    /* I2C bus 1: Y4-F-0229 */ \
    X(PAD_TUNER_BUS_1,   160, TUNER)
#endif

/* The chip's own: ADC channel 9 samples this pad on every board */
#define SL6806_ADC9_PIN 32

#define PAD_NAME(name, pin, owner) name = (pin),
enum { SL6806_PADS(PAD_NAME) SL6806_BOARD_PADS(PAD_NAME) };
#undef PAD_NAME

/* The pad's owner, -1 for a pad not in the map */
static inline int sl6806_pad_owner(unsigned pin)
{
#define PAD_CASE(name, pin, owner) case pin: return PAD_OWNER_##owner;
    switch (pin) {
    SL6806_PADS(PAD_CASE)
    SL6806_BOARD_PADS(PAD_CASE)
    }
#undef PAD_CASE
    return -1;
}

/* Pad settings (the descriptor's cfg) that several drivers use: bits 10:7
 * the function (0 input, 1 output, 15 released), bit 6 the output's level,
 * bits 3:0 the pull (Y4-F-0039, 0195) */
#define PAD_IN_PULLUP   0x00bu      /* Y4-F-0135 */
#define PAD_OUT_LOW     0x080u      /* Y4-F-0185 */
#define PAD_OUT_HIGH    0x0c0u      /* Y4-F-0191 */

#endif
