/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Tengsen players' keys: a resistor ladder on the PMU's ADC (channel 5),
 * the on/off key in the PMU (Lark fact L-F-0031), and whatever else the
 * player has (tengsen_board_keys()).
 */
#include "config.h"
#include "system.h"
#include "button.h"
#include "devlog.h"
#include "button-tengsen.h"

/* The always-on pad keeps its function while the player is off, and
 * nothing else sets it: a TS17 whose pad had been reset lost every ladder
 * key until stock firmware ran again. Stock sets it at every start; so
 * do we. */
void tengsen_ladder_init(void)
{
    LARK_AON_PIN_CTL(LARK_AON_PIN_LADDER) = LARK_AON_LADDER_FUNC;
}

static int read_keys(void)
{
    int buttons = 0;
    uint32_t sample = LARK_PMUADC_DATA(LARK_PMUADC_KEYS) & LARK_PMUADC_MASK;

    for (unsigned i = 0; i < tengsen_ladder_steps; i++) {
        if (sample < tengsen_ladder[i].below) {
            buttons = tengsen_ladder[i].button;
            break;
        }
    }
    buttons |= tengsen_board_keys();
    if (LARK_PMU_KEY & LARK_PMU_KEY_ONOFF)
        buttons |= BUTTON_POWER;
#ifdef LARK_DEV
    static int logged = -1;
    if (buttons != logged) {
        dev_log("keys %02x (ladder %04lx)", buttons, (unsigned long)sample);
        logged = buttons;
    }
#endif
    return buttons;
}

/* A ladder sample taken while a key moves can land on another step, so a
 * change counts once two ticks agree. */
int tengsen_read_keys(void)
{
    static int last, stable;
    int now = read_keys();

    if (now == last)
        stable = now;
    last = now;
#ifdef LARK_DEV
    return stable | dev_held_buttons(); /* a key script's (devlog.h) */
#else
    return stable;
#endif
}
