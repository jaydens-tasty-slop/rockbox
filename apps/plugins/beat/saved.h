/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is kept on the card. */
#ifndef BEAT_SAVED_H
#define BEAT_SAVED_H

#include "rhythm.h"

#define MAX_PRESETS     12
#define PRESET_NAME     24

struct preset {
    char name[PRESET_NAME];
    struct rhythm rhythm;
};

struct settings {
    uint32_t version;
    struct rhythm rhythm;
    uint8_t sound;              /* enum click_sound */
    uint8_t click_percent;
    bool keep_lit;              /* the light stays on while it beats */
    bool repeat_track;
    struct { uint16_t from, to; uint8_t step, bars; } practice;
    uint8_t preset_count;
    struct preset presets[MAX_PRESETS];
};
extern struct settings settings;

/* From the card; the defaults if there are none or they are damaged */
void beat_settings_load(void);
/* To the card, if they have changed. false: they may not be there. */
bool beat_settings_save(void);
/* They couldn't be read, so they won't be saved either */
bool beat_settings_are_unread(void);

#endif
