/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The screen that finds out how the sensor sits in the case: the user tilts
 * the player to the right, then away. */
#ifndef TILT_SETUP_H
#define TILT_SETUP_H

#include "lib/ui/ui.h"
#include "plugintexts/tilt.h"

void setup_open(void);

/* Those of the app, in English. Each has only its own and the shared ones, so
 * it includes plugintexts/tilt_english.h itself. */
extern const struct ui_text_table tilt_texts;

#endif
