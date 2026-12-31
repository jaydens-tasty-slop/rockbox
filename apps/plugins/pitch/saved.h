/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the app keeps in a file. Percent or semitones, and together or apart,
 * are settings of the player's and kept there; so is the tuning itself. */
#ifndef PITCH_SAVED_H
#define PITCH_SAVED_H

#include "plugin.h"

struct saved {
    uint32_t version;
    uint32_t fine_steps;                /* bool: small steps with the keys and
                                         * the - and + buttons */
};
extern struct saved saved;

void saved_load(void);
void saved_save(void);

#endif
