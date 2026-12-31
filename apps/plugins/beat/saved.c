/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "click.h"
#include "lib/ui/ui_saved.h"

#define FILE_NAME   PLUGIN_DATA_DIR "/metronome.dat"
#define SAVED_VERSION     0x4d455401          /* "MET", 1 */

struct settings settings;
static struct ui_saved file = {
    .path = FILE_NAME, .parts = { { &settings, sizeof(settings) } },
};

static void set_defaults(void)
{
    memset(&settings, 0, sizeof(settings));
    settings.version = SAVED_VERSION;
    rhythm_set_defaults(&settings.rhythm);
    settings.sound = SOUND_WOOD;
    settings.click_percent = 80;
    settings.keep_lit = true;
    settings.practice.from = 80;
    settings.practice.to = 120;
    settings.practice.step = 5;
    settings.practice.bars = 4;
}

static bool presets_are_valid(void)
{
    if (settings.preset_count > MAX_PRESETS)
        return false;
    for (int i = 0; i < settings.preset_count; i++) {
        struct preset *preset = &settings.presets[i];
        preset->name[PRESET_NAME - 1] = '\0';
        if (!rhythm_is_valid(&preset->rhythm))
            return false;
    }
    return true;
}

static bool practice_is_valid(void)
{
    return settings.practice.from == clamp_tempo(settings.practice.from) &&
           settings.practice.to == clamp_tempo(settings.practice.to) &&
           settings.practice.step >= 1 && settings.practice.bars >= 1;
}

static bool are_valid(void)
{
    return settings.version == SAVED_VERSION && rhythm_is_valid(&settings.rhythm) &&
           settings.sound < SOUND_COUNT && settings.click_percent <= 100 &&
           practice_is_valid() && presets_are_valid();
}

void beat_settings_load(void)
{
    if (ui_saved_load(&file) && are_valid())
        return;
    set_defaults();
    ui_saved_is_unchanged(&file);
}

bool beat_settings_are_unread(void)
{
    return file.is_unread;
}

bool beat_settings_save(void)
{
    return ui_saved_store(&file) == UI_FILE_SAVED;
}
