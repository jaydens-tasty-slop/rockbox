/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef GPIO_LARK_H
#define GPIO_LARK_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"

/* Clock on and a reset pulse: the module starts from its reset state */
void lark_module_start(int id);
/* A reset pulse only */
void lark_module_reset(int id);
/* Clock only, no reset */
void lark_module_clock(int id, bool on);

/* Pads. The board lists every pad its drivers use, each with the one
 * driver that owns it: LARK_BOARD_PADS(X) in its config, X(name, GPIO,
 * owner), which also names them here (PIN_...). The calls below that set a
 * pad up or drive it take the caller's owner and refuse a pad the board
 * gave another driver, or none (logged in dev builds); LARK_PAD_DEV, a dev
 * probe, may take any pad, logged. No driver writes pad registers itself.
 * The SoC drivers use the names PIN_SD_POWER, PIN_SD_DETECT, PIN_SD_CLK,
 * PIN_SD_BUS0..4 and PIN_BACKLIGHT, which a board with them must list. */
enum lark_pad_owner {
    LARK_PAD_NONE,              /* a pad the board doesn't list */
    LARK_PAD_LCD,
    LARK_PAD_SD,
    LARK_PAD_I2C,
    LARK_PAD_BACKLIGHT,
    LARK_PAD_KEYS,              /* keys, touch, the headphone jack */
    LARK_PAD_AUDIO,
    LARK_PAD_DEV,
};

#define LARK_PAD_NAME(name, pin, owner) name = (pin),
enum { LARK_BOARD_PADS(LARK_PAD_NAME) };

/* Pin function (bits 5:0) and pad settings (bits 14:8) */
void lark_pin_mode(enum lark_pad_owner owner, int pin, uint32_t mode);
/* The pin's whole control word, and putting a saved one back (a probe) */
uint32_t lark_pin_ctl(int pin);
void lark_pin_restore(enum lark_pad_owner owner, int pin, uint32_t ctl);

void lark_gpio_output(enum lark_pad_owner owner, int pin, bool high);
void lark_gpio_input(enum lark_pad_owner owner, int pin);
void lark_gpio_set(enum lark_pad_owner owner, int pin, bool high);
bool lark_gpio_get(int pin);

/* PIN's edge latch on (lark.h), on TRIGGER (LARK_PIN_EDGE_RISING or
 * _FALLING), its pending bit cleared */
void lark_gpio_latch(enum lark_pad_owner owner, int pin, uint32_t trigger);
/* Whether PIN's latch has fired since its last clear, and a clear */
bool lark_gpio_pending(int pin);
void lark_gpio_clear(int pin);

/* The GPIO interrupt, shared by every latched pin: HANDLER runs in it after
 * each of PIN's latched edges; NULL stops it. The interrupt is on while any
 * pin has a handler, and clears every latch it finds set, so a dev probe
 * that polls a latch by hand holds it off meanwhile. Any context. */
void lark_gpio_irq(enum lark_pad_owner owner, int pin, void (*handler)(void));
void lark_gpio_irq_hold(bool hold);

#endif /* GPIO_LARK_H */
