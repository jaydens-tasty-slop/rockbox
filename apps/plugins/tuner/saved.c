/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "notes.h"
#include "lib/ui/ui_saved.h"

#define FILE_NAME       PLUGIN_DATA_DIR "/tuner.dat"
#define SAVED_VERSION   0x54554e01      /* "TUN", 1 */

struct saved saved;
static struct ui_saved file = {
    .path = FILE_NAME, .parts = { { &saved, sizeof(saved) } },
};

static void set_defaults(void)
{
    memset(&saved, 0, sizeof(saved));
    saved.version = SAVED_VERSION;
    saved.reference = 440;
    saved.tone_note = NOTE_A4;
    saved.sensitivity = 7;
    saved.gain = rb->global_settings->rec_mic_gain;
}

static bool is_within(int value, int low, int high)
{
    return value >= low && value <= high;
}

static bool is_valid(void)
{
    return saved.version == SAVED_VERSION &&
           is_within(saved.reference, LOWEST_REFERENCE, HIGHEST_REFERENCE) &&
           saved.instrument < instrument_count &&
           is_within(saved.tone_note, LOWEST_TONE, HIGHEST_TONE) &&
           saved.transpose < 12 &&
           is_within(saved.sensitivity, 1, MAX_SENSITIVITY) &&
           is_within(saved.gain, rb->sound_min(SOUND_MIC_GAIN),
                     rb->sound_max(SOUND_MIC_GAIN));
}

void saved_load(void)
{
    if (ui_saved_load_settings(&file) && is_valid())
        return;
    set_defaults();
    ui_saved_is_unchanged(&file);
}

void saved_store(void)
{
    ui_saved_store_settings(&file);
}
