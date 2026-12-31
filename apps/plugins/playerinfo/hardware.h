/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Facts about the player and its Rockbox, for the screen and the report. */
#ifndef PLAYERINFO_HARDWARE_H
#define PLAYERINFO_HARDWARE_H

#include "plugin.h"

enum hardware_fact {
    FACT_PLAYER, FACT_VERSION, FACT_BUILT, FACT_UP_TIME, FACT_PROCESSOR,
    FACT_MEMORY, FACT_PLUGIN_MEMORY, FACT_SCREEN, FACT_CARD, FACT_DATABASE,
    FACT_SETTINGS, FACT_FEATURES, FACT_COUNT
};

/* Room for a value: the features are the longest */
#define FACT_TEXT 224

const char *hardware_label(enum hardware_fact fact);
/* Fills `text`; empty if this player can't tell */
char *hardware_value(enum hardware_fact fact, char *text, size_t size);

struct card_space { uint64_t total, free; };    /* bytes; total 0: unknown */
struct card_space card_space(void);

#endif
