/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Practice: start slowly, and a little faster every few bars. */
#include "beat.h"
#include "plugintexts/beat.h"

enum { ID_START = 1, ID_FROM, ID_TO, ID_STEP, ID_BARS };

static struct ui_slider from = {
    .min = 20, .max = 300, .step = 5, .id = ID_FROM,
}, to = {
    .min = 20, .max = 300, .step = 5, .id = ID_TO,
}, step = {
    .min = 1, .max = 20, .step = 1, .id = ID_STEP,
}, bars = {
    .min = 1, .max = 16, .step = 1, .id = ID_BARS,
};
static struct ui_slider *const sliders[] = { &from, &to, &step, &bars };

static void practice_enter(void)
{
    metronome_keep_light();
    from.value = settings.practice.from;
    to.value = settings.practice.to;
    step.value = settings.practice.step;
    bars.value = settings.practice.bars;
}

/* How long it takes until the last tempo is reached */
static int seconds_needed(void)
{
    int beats = settings.rhythm.beats * bars.value;
    int milliseconds = 0;

    for (int tempo = from.value; tempo < to.value; tempo += step.value)
        milliseconds += beats * 60000 / tempo;
    return milliseconds / 1000;
}

static void describe(char *text, int size)
{
    char step_text[8], bars_text[8], tempo_text[8], time[12];

    if (to.value <= from.value) {
        rb->strlcpy(text, ui_tr(BEAT_PICK_FASTER), size);
        return;
    }
    rb->snprintf(step_text, sizeof(step_text), "%d", step.value);
    rb->snprintf(bars_text, sizeof(bars_text), "%d", bars.value);
    rb->snprintf(tempo_text, sizeof(tempo_text), "%d", to.value);
    ui_format(text, size, ui_plural(BEAT_PRACTICE_PLAN, bars.value),
              step_text, bars_text, tempo_text,
              ui_format_seconds(time, sizeof(time), seconds_needed()));
}

static void practice_draw(void)
{
    static const ui_text_id labels[] = {
        BEAT_FROM, BEAT_TO, BEAT_STEP, BEAT_BARS
    };
    static const char *const names[] = { "From", "To", "Step", "Bars" };
    struct rect area = ui_screen_area();
    char text[128];

    ui_header(&area, ui_tr(BEAT_PRACTICE), false);
    ui_key_hint_if_room(&area,
                        ui_focus() == ID_START ? ui_tr(BEAT_START) : NULL);
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    ui_button(ui_cut_buttons(&area), ui_tr(BEAT_START),
              UI_PRIMARY, ID_START);
    rect_cut_bottom(&area, ui_metrics.gap);

    describe(text, sizeof(text));
    if (!ui_has_few_lines())            /* the sliders say it, but for how
                                         * long it takes */
        ui_text_wrapped(rect_cut_bottom(&area, (ui_has_large_font() ? 5 : 4) *
                                               ui_metrics.text / 2 + 2), text,
                        ui_colors.text_dim, UI_CENTER);

    for (int i = 0; i < (int)ARRAYLEN(sliders); i++) {
        rb->snprintf(text, sizeof(text), ui_tr(labels[i]), sliders[i]->value);
        ui_slider(labelled_row(rect_row(area, i, ARRAYLEN(sliders), 0),
                               text), sliders[i]);
        ui_name(sliders[i]->id, names[i]);
    }
}

static bool practice_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE && event->target == ID_START) {
        if (to.value <= from.value)
            return true;
        metronome_start_practice();
        ui_pop();
        return true;
    }
    for (int i = 0; i < (int)ARRAYLEN(sliders); i++) {
        if (!ui_slider_event(sliders[i], event))
            continue;
        settings.practice.from = from.value;
        settings.practice.to = to.value;
        settings.practice.step = step.value;
        settings.practice.bars = bars.value;
        return true;
    }
    return false;
}

const struct ui_screen practice_screen = {
    .name = "practice", .enter = practice_enter, .draw = practice_draw,
    .event = practice_event,
};
