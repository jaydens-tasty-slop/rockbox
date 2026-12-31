/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dials.h"
#include "pitch.h"
#include "saved.h"

#define VALUE_TEXT  16

/* ---- values and words ---- */

static void format_percent(char *text, int value)
{
    if (value % PERCENT == 0)
        rb->snprintf(text, VALUE_TEXT, "%d%%", value / PERCENT);
    else
        rb->snprintf(text, VALUE_TEXT, "%d.%d%%", value / PERCENT,
                     value % PERCENT / 10);
    ui_number_signs(text);
}

static void format_semitones(char *text, int cents)
{
    const char *sign = cents > 0 ? "+" : cents < 0 ? "-" : "";
    int size = abs(cents);

    if (size % SEMITONE == 0)
        rb->snprintf(text, VALUE_TEXT, "%s%d", sign, size / SEMITONE);
    else
        rb->snprintf(text, VALUE_TEXT, "%s%d.%02d", sign, size / SEMITONE,
                     size % SEMITONE);
    ui_number_signs(text);
}

static void percent_label(char *text, size_t size, int value)
{
    rb->snprintf(text, size, "%d", value / PERCENT);
}

static void semitone_label(char *text, size_t size, int cents)
{
    rb->snprintf(text, size, "%s%d", cents > 0 ? "+" : "", cents / SEMITONE);
}

/* ---- the dials ---- */

static struct ui_ruler rulers[] = {
    [DIAL_SPEED] = {
        /* what the two limits of the pitch and of time stretch allow */
        .min = 17 * PERCENT, .max = 500 * PERCENT, .mark = PERCENT,
        .pixels = UI_SMALL ? 3 : 5, .label = percent_label,
    },
    [DIAL_PITCH] = { .value = 0 },      /* set_units() */
};

static enum dial_name changed_last;

bool is_in_cents(enum dial_name dial)
{
    return dial == DIAL_PITCH && player_shows_semitones();
}

int dial_value(enum dial_name dial)
{
    if (dial == DIAL_SPEED)
        return tuning.speed;
    return is_in_cents(dial) ? cents_from_pitch(tuning.pitch) : tuning.pitch;
}

static bool is_at_limit(enum dial_name dial)
{
    return tuning.at_limit && dial == changed_last;
}

static void set_tuning(enum dial_name dial, int value)
{
    changed_last = dial;
    if (dial == DIAL_SPEED)
        tuning_set_speed(&tuning, value);
    else if (!is_in_cents(dial))
        tuning_set_pitch(&tuning, value);
    else {
        int cents = ui_clamp(value, -OCTAVE, OCTAVE);
        tuning_set_pitch(&tuning, pitch_from_cents(cents));
        tuning.at_limit |= cents != value;
    }
    tuning_changed();
}

void move_rulers(void)
{
    ui_ruler_move(&rulers[DIAL_SPEED], dial_value(DIAL_SPEED));
    ui_ruler_move(&rulers[DIAL_PITCH], dial_value(DIAL_PITCH));
}

void hold_nudge(int direction)
{
    if (direction == nudge_direction())
        return;
    nudge(direction);
    move_rulers();
}

void set_dial(enum dial_name dial, int value)
{
    hold_nudge(0);
    set_tuning(dial, value);
    move_rulers();
}

void set_units(void)
{
    struct ui_ruler *speed = &rulers[DIAL_SPEED];
    struct ui_ruler *pitch = &rulers[DIAL_PITCH];

    speed->step = saved.fine_steps ? PERCENT / 10 : PERCENT;
    if (is_in_cents(DIAL_PITCH))
        *pitch = (struct ui_ruler){
            .min = -OCTAVE, .max = OCTAVE, .mark = SEMITONE / 10,
            .step = saved.fine_steps ? 1 : SEMITONE / 10,
            .pixels = UI_SMALL ? 3 : 4, .label = semitone_label,
        };
    else
        *pitch = (struct ui_ruler){
            .min = LOWEST_PITCH, .max = HIGHEST_PITCH, .mark = PERCENT,
            .step = speed->step, .pixels = speed->pixels,
            .label = percent_label,
        };
    speed->value = dial_value(DIAL_SPEED);
    pitch->value = dial_value(DIAL_PITCH);
}

/* A key or button pressed, and then held */
static int step_size(enum dial_name dial, bool is_held)
{
    if (is_in_cents(dial))
        return saved.fine_steps && !is_held ? SEMITONE / 10 : SEMITONE;
    if (saved.fine_steps)
        return is_held ? PERCENT : PERCENT / 10;
    return is_held ? 5 * PERCENT : PERCENT;
}

void step_dial(enum dial_name dial, int direction, bool is_held)
{
    set_dial(dial, whole_step(dial_value(dial), step_size(dial, is_held),
                              direction));
}

bool turn_with_finger(const struct ui_event *event)
{
    enum dial_name dial;

    if (ui_ruler_event(&rulers[DIAL_SPEED], event))
        dial = DIAL_SPEED;
    else if (ui_ruler_event(&rulers[DIAL_PITCH], event))
        dial = DIAL_PITCH;
    else
        return false;
    set_tuning(dial, rulers[dial].value);
    /* the other one follows, and this one if it went too far */
    for (int i = DIAL_SPEED; i <= DIAL_PITCH; i++)
        if (rulers[i].value != dial_value(i))
            ui_ruler_move(&rulers[i], dial_value(i));
    return true;
}

/* ---- drawing ---- */

static void format_value(char text[VALUE_TEXT], enum dial_name dial)
{
    if (is_in_cents(dial))
        format_semitones(text, dial_value(dial));
    else
        format_percent(text, dial_value(dial));
}

/* `note` stands beside it. With time stretch, a word about what it costs. */
static const char *name_of(enum dial_name dial, const char *note, int room)
{
    const char *longer = ui_tr(PITCH_SPEED_COSTS);
    bool is_short = UI_SMALL || is_at_limit(dial) ||
                    tuning_stretch(&tuning) == NORMAL;

    if (dial == DIAL_PITCH)
        return ui_tr(PITCH_PITCH);
    if (is_short || ui_text_width(longer) + ui_text_width(note) > room)
        return ui_tr(PITCH_SPEED);
    return longer;
}

static void describe_semitones(char *text, size_t size, int room)
{
    char number[VALUE_TEXT];

    format_semitones(number, cents_from_pitch(tuning.pitch));
    rb->snprintf(text, size, ui_tr(PITCH_SEMITONES), number);
    if (UI_SMALL || ui_text_width(ui_tr(PITCH_PITCH)) +
                    ui_text_width(text) > room)
        rb->snprintf(text, size, ui_tr(PITCH_SEMITONES_SHORT), number);
}

/* The value in the other unit */
static void describe_value(char *text, size_t size, enum dial_name dial,
                           int room)
{
    if (is_at_limit(dial))
        rb->strlcpy(text, ui_tr(PITCH_AT_THE_LIMIT), size);
    else if (dial == DIAL_SPEED) {
        rb->snprintf(text, size, "%d.%02dx", tuning.speed / NORMAL,
                     tuning.speed % NORMAL / PERCENT);
        ui_number_signs(text);
    } else if (is_in_cents(dial))
        format_percent(text, tuning.pitch);
    else
        describe_semitones(text, size, room);
}

static void draw_name_line(struct rect r, enum dial_name dial)
{
    int room = r.w - ui_metrics.gap;
    char note[VALUE_TEXT + 32];

    describe_value(note, sizeof(note), dial, room);
    if (ui_is_read() && !is_at_limit(dial)) {   /* the number below is enough */
        ui_text(r, name_of(dial, note, room), ui_colors.text_dim, UI_LEFT);
        return;
    }
    ui_text_pair(r, name_of(dial, note, room), ui_colors.text_dim, note,
                 is_at_limit(dial) ? ui_colors.negative : ui_colors.text_dim);
}

/* With few lines a dial is one: its name and its value */
static void draw_line_dial(struct rect r, enum dial_name dial)
{
    char text[VALUE_TEXT];

    format_value(text, dial);
    ui_text_pair(r, ui_tr(dial == DIAL_PITCH ? PITCH_PITCH : PITCH_SPEED),
                 ui_colors.text_dim, text, is_at_limit(dial) ? ui_colors.negative
                                         : ui_colors.text);
}

static void draw_number(struct rect r, enum dial_name dial)
{
    char text[VALUE_TEXT];

    format_value(text, dial);
    /* one height for all values */
    int height = ui_digits_fit(r.w, r.h, "100.0%");
    ui_digits(rect_centered(r, r.w, height), text, ui_colors.text, UI_CENTER);
}

void draw_dial(struct rect card, enum dial_name dial, int id)
{
    struct rect r = card;
    int ruler_height = UI_SMALL ? 6 : ui_metrics.text + 8;

    ui_card(card, id);
    if (ui_has_few_lines()) {
        r = rect_inset(r, ui_metrics.gap, 0);
        ui_ruler(rect_cut_bottom(&r, 5), card, &rulers[dial]);
        draw_line_dial(r, dial);
        return;
    }
    r = rect_inset(r, ui_metrics.gap, UI_SMALL ? 2 : 4);
    /* rather a number that can be read than numbers on the ruler */
    if (HAS_NARROW_ROWS && r.h < 2 * ui_metrics.text + ruler_height)
        ruler_height = 6;
    draw_name_line(rect_cut_top(&r, ui_metrics.text), dial);
    struct rect strip = rect_cut_bottom(&r, ruler_height);
    bool mirrored = ui_mirror_pause();  /* less is at the left */
#if UI_TOUCH
    int button = MIN(r.h, ui_metrics.target);
    ui_icon_button(rect_cut_left(&r, button), UI_ICON_MINUS, UI_SECONDARY,
                   id + 1);
    ui_icon_button(rect_cut_right(&r, button), UI_ICON_PLUS, UI_SECONDARY,
                   id + 2);
#endif
    draw_number(rect_inset(r, ui_metrics.gap, UI_SMALL ? 1 : 3), dial);
    ui_ruler(strip, card, &rulers[dial]);
    ui_mirror_resume(mirrored);
}
