/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the clicks sound like and how loud they are. */
#include "beat.h"
#include "lang.h"
#include "plugintexts/beat.h"

enum { ID_CLICKS = 1, ID_VOLUME, ID_LIGHT, ID_SOUNDS = 10 };

static const ui_text_id sound_names[SOUND_COUNT] = {
    [SOUND_WOOD] = BEAT_TOCK, [SOUND_BELL] = BEAT_BELL,
    [SOUND_BEEP] = BEAT_BEEP, [SOUND_LOUD] = BEAT_LOUD,
};

static struct ui_slider clicks = {
    .min = 0, .max = 100, .step = 5, .id = ID_CLICKS,
}, volume = {
    .id = ID_VOLUME,
};

static void sound_enter(void)
{
    metronome_keep_light();
    clicks.value = settings.click_percent;
    volume.min = rb->sound_min(SOUND_VOLUME);
    volume.max = rb->sound_max(SOUND_VOLUME);
    /* some players count in tenths of a dB, and take every fifth */
    volume.step = volume.max - volume.min > 200 ? 5 : 1;
    volume.value = rb->global_status->volume;
}

static void draw_slider(struct rect r, struct ui_slider *slider,
                        const char *label)
{
    char value[12];
    int percent = 100 * (slider->value - slider->min) /
                  (slider->max - slider->min);
    struct rect text = rect_cut_top(&r, ui_metrics.text);

    rb->snprintf(value, sizeof(value), "%d %%", percent);
    ui_text_pair(text, label, ui_colors.text_dim, value, ui_colors.text);
    ui_slider(r, slider);
}

static void draw_light_row(struct rect r)
{
    ui_card(r, ID_LIGHT);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_toggle(rect_cut_right(&r, UI_SMALL ? 20 : 44), settings.keep_lit);
    ui_text(r, ui_tr(BEAT_LIGHT_ON), ui_colors.text, UI_LEFT);
}

static void sound_draw(void)
{
    struct rect area = ui_screen_area();
    const int rows = 2;
    const char *sounds[SOUND_COUNT];

    ui_header(&area, ui_tr(BEAT_SOUND_LIGHT), false);
    ui_key_hint_if_room(&area, ui_tr(BEAT_SET));
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    ui_tr_all(sounds, sound_names, SOUND_COUNT);
    ui_segments(rect_cut_top(&area, ui_metrics.button), sounds,
                SOUND_COUNT, settings.sound, ID_SOUNDS);
    rect_cut_top(&area, ui_metrics.gap);
    draw_light_row(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);
    draw_slider(rect_row(area, 0, rows, ui_metrics.gap), &clicks,
                ui_tr(BEAT_CLICKS));
    draw_slider(rect_row(area, 1, rows, ui_metrics.gap), &volume,
                ui_tr(LANG_VOLUME));
}

static void set_volume(int new_volume)
{
    rb->global_status->volume = new_volume;
    rb->sound_set(SOUND_VOLUME, new_volume);
}

static bool sound_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        if (event->target == ID_LIGHT) {
            settings.keep_lit = !settings.keep_lit;
            metronome_keep_light();
        } else if (event->target >= ID_SOUNDS) {
            settings.sound = event->target - ID_SOUNDS;
            metronome_sound_changed();
            engine_try_sound();
        } else
            return false;
        return true;
    }
    if (ui_slider_event(&clicks, event)) {
        settings.click_percent = clicks.value;
        metronome_sound_changed();
        return true;
    }
    if (ui_slider_event(&volume, event)) {
        set_volume(volume.value);
        return true;
    }
    return false;
}

const struct ui_screen sound_screen = {
    .name = "sound", .enter = sound_enter, .draw = sound_draw,
    .event = sound_event,
};
