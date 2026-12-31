/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS17 keys: six on the ladder, one on GPIO27 (active low) and the on/off
 * key (button-tengsen.c reads them). The headphone jack on GPIO63, low with
 * a plug in.
 */
#include "config.h"
#include "system.h"
#include "button.h"
#include "gpio-lark.h"
#include "button-tengsen.h"

#define PIN_KEY_PAD  0x1800         /* reset default plus pull-up (0x800, L-F-0032) */
/* The jack's pad: with bits 11:8 as the boot chain leaves them, GPIO63
 * reads high with a plug in too; with all four clear and bits 14:12 kept,
 * low (measured 2026-12-15). Which of the four holds it high is not known,
 * so all four go. */
#define PIN_PHONES_PAD_CLR 0xf00

/* Measured steps: Prev 0x0000, centre 0x083c, M 0x1078, Next 0x18e0,
 * Back 0x211c, Vol- 0x2954, none ~0x3190; limits halfway between. */
const struct tengsen_ladder_step tengsen_ladder[] =
{
    { 0x0400, BUTTON_LEFT },
    { 0x0c00, BUTTON_SELECT },
    { 0x1480, BUTTON_UP },
    { 0x1d00, BUTTON_RIGHT },
    { 0x2500, BUTTON_DOWN },
    { 0x2d00, BUTTON_VOL_DOWN },
};
const unsigned tengsen_ladder_steps = ARRAYLEN(tengsen_ladder);

void button_init_device(void)
{
    tengsen_ladder_init();
    lark_pin_mode(LARK_PAD_KEYS, PIN_KEY, PIN_KEY_PAD);
    lark_gpio_input(LARK_PAD_KEYS, PIN_KEY);
    lark_pin_mode(LARK_PAD_KEYS, PIN_PHONES,
                  lark_pin_ctl(PIN_PHONES) & LARK_PIN_PAD_MASK & ~PIN_PHONES_PAD_CLR);
    lark_gpio_input(LARK_PAD_KEYS, PIN_PHONES);
}

/* Polled by the button tick, which debounces it */
bool headphones_inserted(void)
{
    return !lark_gpio_get(PIN_PHONES);
}

int tengsen_board_keys(void)
{
    return lark_gpio_get(PIN_KEY) ? 0 : BUTTON_VOL_UP;
}

int button_read_device(void)
{
    return tengsen_read_keys();
}
