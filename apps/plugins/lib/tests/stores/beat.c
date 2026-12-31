/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../beat/saved.h"

const char *const store_name = "Metronome";
const bool store_is_settings = false;

void store_load(void)
{
    beat_settings_load();
}

int store_number(void) { return settings.preset_count; }

void store_set(int number)
{
    settings.preset_count = number;
    for (int i = 0; i < number; i++)
        rhythm_set_defaults(&settings.presets[i].rhythm);
}

bool store_save(void) { return beat_settings_save(); }
