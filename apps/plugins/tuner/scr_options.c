/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Pitch and names, and how closely the microphone listens. */
#include "tuner.h"
#include "plugintexts/tuner.h"

enum {
    ID_REFERENCE = 1, ID_KEY, ID_GAIN, ID_SENSITIVITY, ID_NAMES = 10
};

/* the first says more than its letter: key_name() */
static const char *const keys[12] = {
    "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B",
};

static struct ui_slider reference = {
    .min = LOWEST_REFERENCE, .max = HIGHEST_REFERENCE, .step = 1,
    .id = ID_REFERENCE,
}, gain = {
    .step = 1, .id = ID_GAIN,
}, sensitivity = {
    .min = 1, .max = MAX_SENSITIVITY, .step = 1, .id = ID_SENSITIVITY,
};

static void options_enter(void)
{
    reference.value = saved.reference;
    gain.min = rb->sound_min(SOUND_MIC_GAIN);
    gain.max = rb->sound_max(SOUND_MIC_GAIN);
    gain.value = saved.gain;
    sensitivity.value = saved.sensitivity;
}

static const char *key_name(int key)
{
    return key == 0 ? ui_tr(TUNER_C_AS_HEARD) : keys[key];
}

/* ---- drawing ---- */

/* A row's label at its left; returns the place for the control */
static struct rect draw_label(struct rect r, const char *label)
{
    /* as wide as the widest label in the player's font */
    int width = MAX(ui_text_width(ui_tr(TUNER_WIDEST_LABEL)), r.w * 3 / 10);
    struct rect left = rect_cut_left(&r, MIN(width, r.w / 2));

    ui_text(left, label, ui_colors.text_dim, UI_LEFT);
    rect_cut_left(&r, ui_metrics.gap);
    return r;
}

static void draw_slider(struct rect r, const char *format,
                        struct ui_slider *slider)
{
    char label[32];

    rb->snprintf(label, sizeof(label), format, slider->value);
    ui_slider(draw_label(r, label), slider);
}

static void options_draw(void)
{
    static const char *const names[] = { "C#", "Db" };
    struct rect area = ui_screen_area(), rows[5];

    ui_header(&area, ui_tr(TUNER_PITCH_NAMES), false);
    ui_key_hint_if_room(&area, ui_tr(TUNER_SET));
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    for (int i = 0; i < (int)ARRAYLEN(rows); i++)
        rows[i] = rect_row(area, i, ARRAYLEN(rows), ui_metrics.gap);

    draw_slider(rows[0], "A %d Hz", &reference);
    ui_segments(draw_label(rows[1], ui_tr(TUNER_NAMES)), names, ARRAYLEN(names),
                saved.flats, ID_NAMES);
    struct rect key = draw_label(rows[2], ui_tr(TUNER_KEY));
    ui_button(key, ui_line_that_fits(key.w - ui_metrics.gap,
                                     key_name(saved.transpose),
                                     keys[saved.transpose]),
              UI_SECONDARY, ID_KEY);
    draw_slider(rows[3], ui_tr(TUNER_GAIN), &gain);
    draw_slider(rows[4], ui_tr(TUNER_REACH), &sensitivity);
}

/* ---- events ---- */

static bool options_activate(int target)
{
    if (target == ID_KEY) {
        const char *names[ARRAYLEN(keys)];
        for (int i = 0; i < (int)ARRAYLEN(keys); i++)
            names[i] = key_name(i);
        int key = ui_choose(ui_tr(TUNER_WRITTEN_C), names, ARRAYLEN(names),
                            saved.transpose);
        if (key >= 0)
            saved.transpose = key;
        return true;
    }
    if (target < ID_NAMES)
        return false;
    saved.flats = target - ID_NAMES;
    return true;
}

static bool options_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
        return options_activate(event->target);
    if (ui_slider_event(&reference, event)) {
        saved.reference = reference.value;
        return true;
    }
    if (ui_slider_event(&gain, event)) {
        saved.gain = gain.value;
        tuner_gain_changed();
        return true;
    }
    if (ui_slider_event(&sensitivity, event)) {
        saved.sensitivity = sensitivity.value;
        return true;
    }
    return false;
}

const struct ui_screen options_screen = {
    .name = "options", .enter = options_enter, .draw = options_draw,
    .event = options_event,
};
