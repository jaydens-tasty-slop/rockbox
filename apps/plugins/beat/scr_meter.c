/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The bar: how many beats, which are strong, and what is between them. */
#include "beat.h"
#include "plugintexts/beat.h"

enum { ID_COUNT = 1, ID_BEFORE, ID_AFTER, ID_STRENGTH, ID_UNITS = 10, ID_DIVISIONS = 20, ID_BEATS = 40 };

static const uint8_t units[] = { 2, 4, 8, 16 };
static const char *const unit_labels[] = { "2", "4", "8", "16" };
static const char *const division_labels[DIVISION_COUNT] = {
    [DIVISION_NONE] = "1", [DIVISION_TWO] = "2", [DIVISION_THREE] = "3",
    [DIVISION_FOUR] = "4", [DIVISION_SWING] = "S",
};
static const ui_text_id division_names[DIVISION_COUNT] = {
    [DIVISION_NONE] = BEAT_PLAIN, [DIVISION_TWO] = BEAT_HALVES,
    [DIVISION_THREE] = BEAT_TRIPLETS, [DIVISION_FOUR] = BEAT_FOURTHS,
    [DIVISION_SWING] = BEAT_SWING,
};

/* Beats that a finger can't tell apart: a tap picks one, and a row below says
 * which, with arrows to those beside it and a button that changes it */
#define MOST_WIDE_BEATS 4
static int picked_beat;

static bool are_beats_picked(void)
{
    return UI_TIGHT_TOUCH && settings.rhythm.beats > MOST_WIDE_BEATS;
}

static struct ui_slider count_slider = {
    .min = 1, .max = MAX_HAND_BEATS, .step = 1, .id = ID_COUNT,
};

static void meter_enter(void)
{
    metronome_keep_light();
    picked_beat = 0;
    count_slider.value = settings.rhythm.beats;
}

/* ---- the beats: a tall bar is an accent, a low one a normal beat ---- */

/* "3, Accent" */
static void name_beat(int id, int beat, char strength)
{
    char name[16];

    if (!ui_is_read())
        return;
    rb->snprintf(name, sizeof(name), "%d, %s", beat + 1,
                 strength == BEAT_ACCENT ? "Accent"
                 : strength == BEAT_SILENT ? "Off" : "On");
    ui_name(id, name);
}

static void draw_beat(struct rect r, int beat)
{
    int id = ID_BEATS + beat;
    char strength = settings.rhythm.pattern[beat];
    int height = strength == BEAT_ACCENT ? r.h : r.h * 45 / 100;
    int radius = MIN(ui_metrics.radius / 2, r.w / 2);
    struct rect slot = r;

    ui_target(r, id);
    name_beat(id, beat, strength);
    ui_fill_round(slot, radius, ui_is_pressed(id) ? ui_colors.surface_high
                                                  : ui_colors.surface);
    struct rect bar = rect_cut_bottom(&r, height);
    if (strength == BEAT_SILENT)
        ui_outline_round(bar, radius, UI_SMALL ? 1 : 2, ui_colors.outline);
    else
        ui_fill_round(bar, radius, strength == BEAT_ACCENT
                                   ? ui_colors.accent : ui_colors.text_dim);
    if (ui_is_focused(id) || (are_beats_picked() && beat == picked_beat))
        ui_outline_round(rect_inset(slot, -1, -1), radius, 2, ui_colors.text);
}

static void draw_beats(struct rect r)
{
    int beats = settings.rhythm.beats;
    int gap = beats > 8 ? 2 : ui_metrics.gap / 2;

    /* the bar runs from left to right in every language */
    bool mirrored = ui_mirror_pause();
    for (int beat = 0; beat < beats; beat++)
        draw_beat(rect_column(r, beat, beats, gap), beat);
    ui_mirror_resume(mirrored);
}

static void draw_picked_beat(struct rect r)
{
    char label[32];
    char strength = settings.rhythm.pattern[picked_beat];
    int arrow = ui_metrics.target;

    ui_icon_button(rect_cut_left(&r, arrow), UI_ICON_BACK, UI_SECONDARY,
                   ID_BEFORE);
    ui_icon_button(rect_cut_right(&r, arrow), UI_ICON_FORWARD, UI_SECONDARY,
                   ID_AFTER);
    ui_name(ID_BEFORE, "Previous");
    ui_name(ID_AFTER, "Next");
    r = rect_inset(r, ui_metrics.gap / 2, 0);
    rb->snprintf(label, sizeof(label), "%d: %s", picked_beat + 1,
                 ui_tr(strength == BEAT_ACCENT ? BEAT_HOW_ACCENTED
                       : strength == BEAT_SILENT ? BEAT_HOW_MUTED
                       : BEAT_HOW_NORMAL));
    ui_say_changes(r);
    ui_button(r, label, UI_SECONDARY, ID_STRENGTH);
}

/* ---- the screen ---- */

static int unit_index(void)
{
    for (int i = 0; i < (int)ARRAYLEN(units); i++)
        if (units[i] == settings.rhythm.unit)
            return i;
    return 0;
}

/* What the short labels of the lower rows mean: "Note 4", "Triplets" */
static void name_labels(void)
{
    char name[12];

    if (!ui_is_read())
        return;
    if (UI_TIGHT_TOUCH) {               /* an arrow says the value itself */
        for (int i = 0; i < (int)ARRAYLEN(units); i++)
            ui_name(ID_UNITS + i, "Note");
        return;
    }
    for (int i = 0; i < (int)ARRAYLEN(units); i++) {
        rb->snprintf(name, sizeof(name), "Note %d", units[i]);
        ui_name(ID_UNITS + i, name);
    }
    for (int i = 0; i < DIVISION_COUNT; i++)
        ui_name(ID_DIVISIONS + i, ui_tr(division_names[i]));
}

static void draw_count(struct rect r)
{
    char count[24];

    rb->snprintf(count, sizeof(count), ui_tr(BEAT_BEATS_VALUE),
                 settings.rhythm.beats);
    ui_slider(labelled_row(r, count), &count_slider);
    ui_name(count_slider.id, "Beats");
}

/* Rows a finger high, and the beats in what they leave */
static void draw_tight(struct rect area)
{
    static const char *const notes[] = { "1/2", "1/4", "1/8", "1/16" };
    const char *divisions[DIVISION_COUNT];
    const int gap = ui_metrics.gap / 2;
    struct rect last = rect_cut_bottom(&area, ui_metrics.target);

    ui_tr_all(divisions, division_names, DIVISION_COUNT);
    ui_segments(rect_column(last, 0, 2, 2 * gap), notes, ARRAYLEN(units),
                unit_index(), ID_UNITS);
    ui_segments(rect_column(last, 1, 2, 2 * gap), divisions,
                DIVISION_COUNT, settings.rhythm.division, ID_DIVISIONS);
    name_labels();
    rect_cut_bottom(&area, gap);
    draw_count(rect_cut_bottom(&area, ui_metrics.target));

    struct rect picked = rect_cut_bottom(&area, ui_metrics.target);
    if (are_beats_picked())
        draw_picked_beat(picked);
    else
        ui_text(picked, ui_tr(BEAT_TAP_BEAT), ui_colors.text_dim, UI_CENTER);
    rect_cut_bottom(&area, gap);
    draw_beats(area);
}

static void meter_draw(void)
{
    struct rect area = ui_screen_area();
    char title[32], meter[8];
    const int rows = 3;

    rb->snprintf(meter, sizeof(meter), "%d/%d", settings.rhythm.beats,
                 settings.rhythm.unit);
    rb->snprintf(title, sizeof(title), ui_tr(BEAT_METER_TITLE), meter);
    ui_header(&area, title, false);
    if (UI_TIGHT_TOUCH) {
        draw_tight(area);
        return;
    }
    ui_key_hint_if_room(&area, ui_tr(BEAT_SET));
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);

    int row = UI_TOUCH ? ui_metrics.target : ui_metrics.row;
    struct rect controls = rect_cut_bottom(
        &area, rows * row + (rows - 1) * ui_metrics.gap);
    rect_cut_bottom(&area, ui_metrics.gap);
    if (!ui_has_few_lines())
        ui_text(rect_cut_bottom(&area, ui_metrics.text),
                ui_tr(BEAT_METER_LEGEND), ui_colors.text_dim, UI_CENTER);
    rect_cut_bottom(&area, ui_metrics.gap);
    rect_cut_top(&area, 1);
    draw_beats(area);

    draw_count(rect_row(controls, 0, rows, ui_metrics.gap));
    ui_segments(labelled_row(rect_row(controls, 1, rows, ui_metrics.gap),
                             ui_tr(BEAT_NOTE)), unit_labels, ARRAYLEN(units),
                unit_index(), ID_UNITS);
    ui_segments(labelled_row(rect_row(controls, 2, rows, ui_metrics.gap),
                             ui_tr(division_names[settings.rhythm.division])),
                division_labels, DIVISION_COUNT, settings.rhythm.division,
                ID_DIVISIONS);
    name_labels();
}

static bool meter_activate(int target)
{
    struct rhythm *rhythm = &settings.rhythm;

    if (target == ID_BEFORE || target == ID_AFTER) {
        int step = target == ID_AFTER ? 1 : rhythm->beats - 1;

        picked_beat = (picked_beat + step) % rhythm->beats;
        return true;
    }
    if (target >= ID_BEATS && are_beats_picked()) {
        picked_beat = target - ID_BEATS;
        return true;
    }
    if (target == ID_STRENGTH)
        rhythm_next_strength(rhythm, picked_beat);
    else if (target >= ID_BEATS)
        rhythm_next_strength(rhythm, target - ID_BEATS);
    else if (target >= ID_DIVISIONS)
        rhythm->division = target - ID_DIVISIONS;
    else if (target >= ID_UNITS)
        rhythm_set_meter(rhythm, rhythm->beats, units[target - ID_UNITS]);
    else
        return false;
    metronome_rhythm_changed();
    return true;
}

static bool meter_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
        return meter_activate(event->target);
    if (!ui_slider_event(&count_slider, event))
        return false;
    if (count_slider.value != settings.rhythm.beats) {
        rhythm_set_meter(&settings.rhythm, count_slider.value,
                         settings.rhythm.unit);
        picked_beat = MIN(picked_beat, settings.rhythm.beats - 1);
        metronome_rhythm_changed();
    }
    return true;
}

const struct ui_screen meter_screen = {
    .name = "meter", .enter = meter_enter, .draw = meter_draw,
    .event = meter_event,
};
