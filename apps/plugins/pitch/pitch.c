/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Pitch and Speed: how fast and how high the music plays, and a part of the
 * song over and over. This file joins the values to the sound, whichever
 * screen shows. */
#include "pitch.h"
#include "arguments.h"
#include "loop.h"
#include "saved.h"
#include "plugintexts/pitch_english.h"

#define HEARD_HZ 10                     /* changes heard, at most */
#define LOOP_HZ  20

struct tuning tuning;

/* ---- the sound follows ---- */

static bool sound_is_behind;
static long heard_at;

static void let_hear(void)
{
    player_set(&tuning);
    sound_is_behind = false;
    heard_at = *rb->current_tick;
}

static void set_poll_rate(void)
{
    ui_set_poll_rate(loop_is_on() ? LOOP_HZ : sound_is_behind ? HEARD_HZ : 0);
}

void tuning_changed(void)
{
    sound_is_behind = true;
    if (TIME_AFTER(*rb->current_tick, heard_at + HZ / HEARD_HZ))
        let_hear();
    set_poll_rate();
}

void loop_changed(void)
{
    set_poll_rate();
}

static void poll(void)
{
    struct song song;

    if (sound_is_behind)
        let_hear();
    if (loop_is_on()) {
        song_read(&song);
        if (loop_poll(&song))
            ui_redraw();
    }
    set_poll_rate();
}

/* ---- the nudge ---- */

static int nudged;
static struct tuning before_nudge;

int nudge_direction(void)
{
    return nudged;
}

void nudge(int direction)
{
    if (direction == nudged)
        return;
    if (nudged)
        tuning = before_nudge;
    before_nudge = tuning;
    nudged = direction;
    if (direction)
        tuning_set_speed(&tuning, tuning.speed +
                                  direction * NUDGE_PERCENT * PERCENT);
    let_hear();                         /* at once: it is in time with a hand */
    ui_redraw();
}

/* ---- the app ---- */

int pitch_menu(const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = ui_tr(PITCH_NAME), .entries = entries, .count = count,
        .help = ui_tr(PITCH_HELP), .help_part = ui_tr(PITCH_KEYS_HELP),
        .about = ui_tr(PITCH_ABOUT),
    };

    return ui_app_menu(&menu);
}

static void leave(enum plugin_status status)
{
    (void)status;
    nudge(0);
    if (sound_is_behind)
        let_hear();
    loop_clear();
    player_save_settings(tuning.apart);
    saved_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app pitch_app = {
        .name = "pitch", .first = &tuning_screen, .poll = poll,
        .leave = leave, .texts = &pitch_texts,
    };
    enum plugin_status status = PLUGIN_OK;

    ui_texts_load(pitch_app.texts);     /* arguments_run() says something */
    player_open();
    if (!parameter || arguments_run(parameter)) {
        tuning = player_get();
        saved_load();
        status = ui_run(&pitch_app);
    }
    player_close();
    return status;
}
