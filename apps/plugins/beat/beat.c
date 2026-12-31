/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Metronome. The sound is made in engine.c, the order of beats in sequence.c
 * and the picture in stage.c; this file joins them for the screens. */
#include "beat.h"
#include "tapping.h"
#include "lib/helper.h"
#include "plugintexts/beat.h"
#include "plugintexts/beat_english.h"

#define POLL_HZ 10                      /* while it beats */

struct track track;
char track_name[48];

/* What is set by hand, as a part without an end */
static struct part hand_part = {
    .label = "", .gain = FULL_GAIN, .pattern = settings.rhythm.pattern,
};

/* ---- playing ---- */

void metronome_keep_light(void)
{
    if (settings.keep_lit && engine_running())
        backlight_ignore_timeout();
    else
        backlight_use_settings();
}

void metronome_start(void)
{
    engine_play();
    ui_set_poll_rate(POLL_HZ);
    metronome_keep_light();
    ui_log("start at %d", metronome_tempo());
}

static void at_rest(void)
{
    ui_set_poll_rate(0);
    metronome_keep_light();
    ui_log("stopped");
}

void metronome_stop(void)
{
    engine_stop();
    if (!track.part_count)
        engine_sequence.at = (struct position){ 0 };
    at_rest();
}

void metronome_toggle(void)
{
    if (engine_running())
        metronome_stop();
    else
        metronome_start();
}

/* The tempo on the screen changes by itself in practice and in tracks */
static void redraw_new_tempo(void)
{
    static int shown;

    if (shown != metronome_tempo()) {
        shown = metronome_tempo();
        ui_redraw();
    }
}

static void poll(void)
{
    if (tapping_given_up(*rb->current_tick)) {
        metronome_stop();
        ui_redraw();
    }
    if (!engine_running())
        return;
    rb->reset_poweroff_timer();
    if (!engine_poll()) {
        at_rest();
        ui_redraw();
    }
    redraw_new_tempo();
}

/* ---- the tempo ---- */

int metronome_tempo(void)
{
    struct heard heard;

    if (engine_heard(&heard))
        return heard.beat.tempo;
    if (engine_sequence.tempo)
        return engine_sequence.tempo;
    return sequence_beat(&engine_sequence, SAMPR_44).tempo;
}

bool metronome_practising(void)
{
    return engine_sequence.practice.active;
}

static void end_practice(void)
{
    engine_lock();
    engine_sequence.practice.active = false;
    engine_unlock();
}

void metronome_set_tempo(int tempo)
{
    end_practice();
    settings.rhythm.tempo = clamp_tempo(tempo);
    engine_set_tempo(settings.rhythm.tempo);
}

void metronome_tap(void)
{
    int tempo = tapping_add(*rb->current_tick);

    if (tempo)
        metronome_set_tempo(tempo);
    engine_tap(tempo == 0);
    metronome_start();
}

void metronome_start_practice(void)
{
    metronome_stop();
    engine_sequence.tempo = settings.practice.from;
    engine_sequence.practice = (struct practice){
        .active = true, .target = settings.practice.to,
        .step = settings.practice.step, .bars = settings.practice.bars,
    };
    metronome_start();
}

/* ---- the rhythm and the sound ---- */

void metronome_rhythm_changed(void)
{
    const struct rhythm *rhythm = &settings.rhythm;

    engine_lock();
    hand_part.beats = rhythm->beats;
    hand_part.unit = hand_part.tempo_unit = rhythm->unit;
    hand_part.division = rhythm->division;
    if (engine_sequence.at.beat >= rhythm->beats)
        engine_sequence.at.beat = 0;
    engine_unlock();
}

void metronome_sound_changed(void)
{
    engine_set_sound(settings.sound, settings.click_percent);
}

struct position metronome_position(void)
{
    struct heard heard;

    return engine_heard(&heard) ? heard.beat.at : engine_sequence.at;
}

const struct part *metronome_part(void)
{
    return &engine_sequence.parts[metronome_position().part];
}

/* ---- shared by the screens ---- */

struct rect labelled_row(struct rect r, const char *label)
{
    /* as wide as the widest label in the player's font */
    int width = MAX(ui_text_width(ui_tr(BEAT_WIDEST_LABEL)), r.w * 3 / 10);
    struct rect left = rect_cut_left(&r, MIN(width, r.w / 2));

    ui_text(left, label, ui_colors.text_dim, UI_LEFT);
    rect_cut_left(&r, ui_metrics.gap);
    return r;
}

/* ---- a track file ---- */

static void read_track(const char *path)
{
    static char line[1024];
    int file = rb->open(path, O_RDONLY);

    track_clear(&track);
    path_title(track_name, sizeof(track_name), path);
    if (file < 0)
        return;
    for (int number = 1; rb->read_line(file, line, sizeof(line)) > 0;
         number++)
        track_add_line(&track, line, number);
    rb->close(file);
    ui_log("track %s: %d parts, %d errors", track_name, track.part_count,
           track.error_count);
}

static void leave(enum plugin_status status)
{
    bool may_speak = status != PLUGIN_USB_CONNECTED &&
                     status != PLUGIN_POWEROFF;

    engine_stop();
    backlight_use_settings();
    if (!beat_settings_save() && may_speak && !beat_settings_are_unread())
        ui_splash(3 * HZ, ui_tr(BEAT_NOT_SAVED));
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app app = {
        .name = "metronome", .first = &main_screen, .poll = poll,
        .leave = leave, .own_backlight = true, .texts = &beat_texts,
    };

    beat_settings_load();
    metronome_rhythm_changed();
    metronome_sound_changed();
    engine_sequence = (struct sequence){
        .parts = &hand_part, .part_count = 1,
        .tempo = settings.rhythm.tempo,
    };
#ifdef SIMULATOR
    /* the simulator's tests start plugins without a file */
    static const char test_track[] = PLUGIN_DATA_DIR "/test.tempo";
    if (!parameter && rb->file_exists(test_track))
        parameter = test_track;
#endif
    if (parameter) {
        read_track(parameter);
        app.first = &track_screen;
    }
    if (track.part_count > 0)
        engine_sequence = (struct sequence){
            .parts = track.parts, .part_count = track.part_count,
            .repeat = settings.repeat_track,
        };
    return ui_run(&app);
}
