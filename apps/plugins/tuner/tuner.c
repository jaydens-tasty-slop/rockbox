/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tuner. The pitch is found in pitch.c, made steady in follower.c and shown
 * by gauge.c; this file has the microphone and the tone take turns. */
#include "tuner.h"
#include "listener.h"
#include "tone.h"
#include "plugintexts/tuner_english.h"

int locked_string = NO_STRING;
static bool tone_playing;

/* ---- listening ---- */

/* The quietest sound that is looked at, for each sensitivity from 1 */
static int quietest_level(void)
{
    static const uint16_t levels[MAX_SENSITIVITY] = {
        3000, 1500, 800, 400, 200, 120, 60, 30, 15, 8,
    };

    return levels[saved.sensitivity - 1];
}

const struct instrument *tuner_instrument(void)
{
    return &instruments[saved.instrument];
}

/* The note the player means to tune to */
static int wanted_note(int pitch)
{
    const struct instrument *instrument = tuner_instrument();

    if (saved.instrument == 0)
        return NO_NOTE;
    if (locked_string != NO_STRING)
        return instrument->strings[locked_string];
    return instrument->strings[nearest_string(instrument, pitch)];
}

bool tuner_listen(void)
{
    struct pitch heard;
    struct reading before = reading;

    if (tone_playing || !listener_hear(quietest_level(), &heard) ||
        ui_is_speaking())               /* it would hear that */
        return false;
    if (heard.millihertz) {
        int pitch = pitch_from_millihertz(heard.millihertz, saved.reference);
        follower_hear(pitch, heard.millihertz, wanted_note(pitch));
    } else
        follower_miss();
    if (reading.in_tune && !before.in_tune)
        ui_log("in tune: note %d, %d.%03d Hz", reading.note,
               reading.millihertz / 1000, reading.millihertz % 1000);
    return rb->memcmp(&before, &reading, sizeof(reading)) != 0;
}

void tuner_gain_changed(void)
{
    listener_set_gain(saved.gain);
}

void tuner_set_instrument(int index)
{
    tuner_stop_tone();
    saved.instrument = index;
    locked_string = NO_STRING;
    follower_reset();
}

int tuner_written(int note)
{
    return saved.instrument ? note : note - saved.transpose;
}

/* ---- the tone ---- */

int tuner_tone_note(void)
{
    const struct instrument *instrument = tuner_instrument();

    if (saved.instrument == 0)
        return saved.tone_note;
    if (locked_string != NO_STRING)
        return instrument->strings[locked_string];
    return reading.note != NO_NOTE ? reading.note : instrument->strings[0];
}

bool tuner_tone_playing(void)
{
    return tone_playing;
}

/* Also while it plays: it changes to the note that is wanted now */
void tuner_play_tone(void)
{
    if (!tone_playing)
        listener_stop();
    tone_playing = true;
    tone_start(millihertz_of_note(tuner_tone_note(), saved.reference));
    ui_log("tone %d", tuner_tone_note());
}

static void start_listening(void)
{
    listener_start();
    tuner_gain_changed();
}

void tuner_stop_tone(void)
{
    if (!tone_playing)
        return;
    tone_stop();
    tone_playing = false;
    start_listening();
}

/* ---- */

static void leave(enum plugin_status status)
{
    saved_store();
    if (status == PLUGIN_POWEROFF)      /* it can fail: then we go on */
        return;
    if (tone_playing)
        tone_stop();
    else
        listener_stop();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "tuner", .first = &tuner_screen, .leave = leave,
        .texts = &tuner_texts,
    };

    (void)parameter;
    saved_load();
    listener_init();
    start_listening();
    return ui_run(&app);
}
