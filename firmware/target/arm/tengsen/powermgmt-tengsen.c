/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Tengsen players' cell levels and discharge table (power-lark.c reads
 * them). Measured on the TS17; the TS28 runs the same stock application, so
 * the same power-off levels, and its cell's curve is a GUESS (the TS17's)
 * until a battery run measures it. */
#include "config.h"
#include "powermgmt.h"

/* Stock powers off at 3350 mV on a loaded reading, on the same ADC scale as
 * ours, on both players; it warns at 3500 on the TS17 and at 3400 on the
 * TS28 (stock's values, firmware analysis). */
unsigned short battery_level_disksafe = 3400;
unsigned short battery_level_shutoff = 3350;

/* Measured on this cell: R-A 1 (2026-11-13), MP3 to headphones from the
 * charger's full to the 3350 mV power-off in 27.3 h, readings by time.
 * Its last 1.6 h played 3-10 dB louder. */
unsigned short percent_to_volt_discharge[11] =
{
    3350, 3538, 3664, 3782, 3831, 3861, 3914, 3989, 4018, 4047, 4179
};

/* While charging: a generic Li-ion curve, a GUESS until a charge from
 * empty is measured. It sets only the level shown on USB power. */
unsigned short percent_to_volt_charge[11] =
{
    3480, 3700, 3790, 3840, 3880, 3920, 3970, 4030, 4100, 4170, 4200
};
