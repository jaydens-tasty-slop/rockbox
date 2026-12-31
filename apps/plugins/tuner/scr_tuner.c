/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen: the gauge, what to do, the strings and the tone. */
#include "tuner.h"
#include "plugintexts/tuner.h"

enum {
    ID_TONE = 1, ID_INSTRUMENT, ID_LOWER, ID_HIGHER, ID_STRINGS = 10
};

#define LISTEN_HZ   20
#define NEAR        30                  /* tenths of a cent: right, if it stays */

static struct rect live_area;           /* what follows the sound */

/* in the order of instruments[] */
static const ui_text_id instrument_names[] = {
    TUNER_ANY_NOTE, TUNER_GUITAR, TUNER_GUITAR_LOW_D, TUNER_BASS,
    TUNER_BASS_5, TUNER_UKULELE, TUNER_VIOLIN, TUNER_VIOLA, TUNER_CELLO,
    TUNER_BANJO,
};

/* ---- what to do ---- */

struct advice { enum ui_icon icon; ui_color color; char text[48]; };

/* What to do, and the same for more than a semitone off */
static void turn_texts(bool low, int *in_cents, int *a_lot)
{
    bool is_short = ui_has_few_lines() && !ui_is_read();

    if (saved.instrument != 0) {
        *in_cents = is_short ? (low ? TUNER_TIGHTEN_SHORT : TUNER_LOOSEN_SHORT)
                             : (low ? TUNER_TIGHTEN : TUNER_LOOSEN);
        *a_lot = low ? TUNER_TIGHTEN_A_LOT : TUNER_LOOSEN_A_LOT;
    } else {
        *in_cents = is_short ? (low ? TUNER_TOO_LOW_SHORT : TUNER_TOO_HIGH_SHORT)
                             : (low ? TUNER_TOO_LOW : TUNER_TOO_HIGH);
        *a_lot = low ? TUNER_TOO_LOW_A_LOT : TUNER_TOO_HIGH_A_LOT;
    }
}

static void advise_to_turn(struct advice *advice)
{
    bool low = reading.off < 0;
    int cents = (abs(reading.off) + 5) / 10;
    int in_cents, a_lot;

    turn_texts(low, &in_cents, &a_lot);
    advice->icon = low ? UI_ICON_UP : UI_ICON_DOWN;
    advice->color = ui_colors.accent;
    if (cents > 99)
        rb->strlcpy(advice->text, ui_tr(a_lot), sizeof(advice->text));
    else
        rb->snprintf(advice->text, sizeof(advice->text), ui_tr(in_cents),
                     cents);
}

static struct advice advice(void)
{
    struct advice advice = { UI_ICON_NONE, ui_colors.text_dim, "" };

    if (tuner_tone_playing()) {
        advice.icon = UI_ICON_NOTE;
        advice.color = ui_colors.text;
        rb->strlcpy(advice.text, ui_tr(TUNER_PLAYING), sizeof(advice.text));
    } else if (!reading.sounding)
        rb->strlcpy(advice.text, ui_tr(TUNER_LISTENING), sizeof(advice.text));
    else if (reading.in_tune) {
        advice.icon = UI_ICON_CHECK;
        advice.color = ui_colors.positive;
        rb->strlcpy(advice.text, ui_tr(TUNER_IN_TUNE), sizeof(advice.text));
    } else if (abs(reading.off) <= NEAR)
        rb->strlcpy(advice.text, ui_tr(TUNER_NEARLY), sizeof(advice.text));
    else
        advise_to_turn(&advice);
    return advice;
}

static void draw_advice(struct rect r)
{
    struct advice now = advice();
    int icon = now.icon == UI_ICON_NONE ? 0 : ui_metrics.text;
    int width = ui_text_width(now.text) + (icon ? icon + ui_metrics.gap : 0);

    r = rect_centered(r, MIN(width + 2, r.w), r.h);
    if (icon) {
        ui_icon(rect_cut_left(&r, icon), now.icon, now.color);
        rect_cut_left(&r, ui_metrics.gap);
    }
    ui_text(r, now.text, now.color, UI_LEFT);
}

static void draw_frequency(struct rect r)
{
    char text[24];
    int millihertz = tuner_tone_playing()
        ? millihertz_of_note(tuner_tone_note(), saved.reference)
        : reading.millihertz;
    int tenths = (millihertz + 50) / 100;

    if (!millihertz)
        return;
    rb->snprintf(text, sizeof(text), "%d.%d Hz", tenths / 10, tenths % 10);
    ui_number_signs(text);
    ui_text(r, text, ui_colors.text_dim, UI_CENTER);
}

/* ---- the strings, or the tone's note ---- */

/* The note whose string is lit; NO_NOTE: none */
static int lit_note(void)
{
    if (tuner_tone_playing())
        return tuner_tone_note();
    return reading.sounding ? reading.note : NO_NOTE;
}

static void draw_string(struct rect r, int index)
{
    int note = tuner_instrument()->strings[index];
    bool lit = note == lit_note();
    char text[8];

    note_text(note, saved.flats, text, sizeof(text));
    /* six in a row leave no room for a button's own margins */
    ui_button(r, "", lit ? UI_PRIMARY : UI_SECONDARY, ID_STRINGS + index);
    ui_text(r, text, lit ? ui_colors.on_accent : ui_colors.text, UI_CENTER);
    ui_spoken_state(r, index == locked_string);
    if (index == locked_string)         /* only this one is listened for */
        ui_fill((struct rect){ r.x + r.w / 4,
                               rect_bottom(r) - (UI_SMALL ? 4 : 9),
                               r.w / 2, UI_SMALL ? 1 : 2 },
                lit ? ui_colors.on_accent : ui_colors.accent);
}

static void draw_tone_note(struct rect r)
{
    char text[8];

    note_text(tuner_written(saved.tone_note), saved.flats, text,
              sizeof(text));
    ui_icon_button(rect_column(r, 0, 3, ui_metrics.gap), UI_ICON_MINUS,
                   UI_SECONDARY, ID_LOWER);
    ui_say_changes(rect_column(r, 1, 3, ui_metrics.gap));
    ui_text(rect_column(r, 1, 3, ui_metrics.gap), text, ui_colors.text,
            UI_CENTER);
    ui_icon_button(rect_column(r, 2, 3, ui_metrics.gap), UI_ICON_PLUS,
                   UI_SECONDARY, ID_HIGHER);
}

static void draw_choice_row(struct rect r)
{
    int count = string_count(tuner_instrument());

    /* strings and notes go up from left to right in every language */
    bool mirrored = ui_mirror_pause();

    if (count == 0)
        draw_tone_note(r);
    for (int i = 0; i < count; i++)
        draw_string(rect_column(r, i, count, ui_metrics.gap / 2), i);
    ui_mirror_resume(mirrored);
}

static void draw_action_row(struct rect r)
{
    char note[8], text[32];
    bool playing = tuner_tone_playing();

    ui_button(rect_cut_left(&r, (r.w - ui_metrics.gap) * 6 / 10),
              ui_tr(instrument_names[saved.instrument]), UI_SECONDARY,
              ID_INSTRUMENT);
    rect_cut_left(&r, ui_metrics.gap);
    note_text(tuner_tone_note(), saved.flats, note, sizeof(note));
    if (playing)
        rb->strlcpy(text, ui_tr(UI_STOP), sizeof(text));
    else if (saved.instrument)
        rb->snprintf(text, sizeof(text), ui_tr(TUNER_PLAY_NOTE), note);
    else                    /* without strings the note stands above */
        rb->strlcpy(text, ui_tr(TUNER_PLAY), sizeof(text));
    ui_button(r, text, playing ? UI_PRIMARY : UI_SECONDARY, ID_TONE);
}

/* ---- the screen ---- */

static int select_hint_text(void)
{
    int id = ui_focus();

    if (id == ID_INSTRUMENT)
        return TUNER_HINT_CHOOSE;
    if (id == ID_TONE)
        return tuner_tone_playing() ? UI_STOP : TUNER_HINT_PLAY;
    if (id < ID_STRINGS)
        return TUNER_HINT_TONE;
    return id - ID_STRINGS == locked_string ? TUNER_HINT_ANY_STRING
                                            : TUNER_HINT_ONLY_STRING;
}

static void tuner_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TUNER_NAME), true);
    ui_key_hint_if_room(&area, ui_tr(select_hint_text()));
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    draw_action_row(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);
    draw_choice_row(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);

    live_area = area;
    ui_say_changes(area);
    if (!ui_is_crowded()) {             /* the note needs the room more */
        draw_frequency(rect_cut_bottom(&area, ui_metrics.text));
        rect_cut_bottom(&area, UI_SMALL ? 0 : 2);
    }
    draw_advice(rect_cut_bottom(&area, ui_metrics.text));
    rect_cut_bottom(&area, ui_metrics.gap);
    gauge_draw(area);
}

/* Once, when it becomes so. How far off it is comes with Select. */
static void say_in_tune(void)
{
    static bool was_in_tune;
    char text[24];

    if (ui_speaks() && reading.in_tune && !was_in_tune) {
        note_text(reading.note, saved.flats, text, sizeof(text));
        rb->strlcat(text, ", In tune", sizeof(text));
        ui_say(text);
    }
    was_in_tune = reading.in_tune;
}

static void tuner_tick(void)
{
    int lit_before = lit_note();

    if (!tuner_listen())
        return;
    say_in_tune();
    gauge_follow();
    if (lit_note() != lit_before)
        ui_redraw();                    /* the strings too */
    else
        ui_redraw_rect(live_area);
}

/* ---- events ---- */

static void choose_instrument(void)
{
    const char *names[ARRAYLEN(instrument_names)];
    int count = MIN(instrument_count, (int)ARRAYLEN(names));

    ui_tr_all(names, instrument_names, count);
    int chosen = ui_choose(ui_tr(TUNER_INSTRUMENT), names, count,
                           saved.instrument);
    if (chosen >= 0)
        tuner_set_instrument(chosen);
}

static void open_menu(void)
{
    static const ui_text_id entries[] = {
        TUNER_INSTRUMENT, TUNER_PITCH_NAMES,
    };
    const char *texts[ARRAYLEN(entries)];
    const struct ui_app_menu menu = {
        .title = ui_tr(TUNER_NAME), .entries = texts,
        .count = ARRAYLEN(entries),
        .no_playback = true,            /* it records and plays tones */
        .help = ui_tr(TUNER_HELP),
    };

    ui_tr_all(texts, entries, ARRAYLEN(entries));
    switch (ui_app_menu(&menu)) {
    case 0:
        choose_instrument();
        break;
    case 1:
        tuner_stop_tone();
        ui_push(&options_screen);
        break;
    default:
        break;
    }
}

/* A string is locked, or let go; while the tone plays it gives that string's */
static void select_string(int index)
{
    bool again = index == locked_string && !tuner_tone_playing();

    locked_string = again ? NO_STRING : index;
    if (tuner_tone_playing())
        tuner_play_tone();
    else
        follower_reset();
}

static void move_tone(int steps)
{
    saved.tone_note = ui_clamp(saved.tone_note + steps, LOWEST_TONE,
                               HIGHEST_TONE);
    if (tuner_tone_playing())
        tuner_play_tone();
}

static bool tuner_activate(int target)
{
    switch (target) {
    case ID_TONE:
        if (tuner_tone_playing())
            tuner_stop_tone();
        else
            tuner_play_tone();
        break;
    case ID_INSTRUMENT:
        choose_instrument();
        break;
    case ID_LOWER:
        move_tone(-1);
        break;
    case ID_HIGHER:
        move_tone(1);
        break;
    default:
        select_string(target - ID_STRINGS);
        break;
    }
    return true;
}

static bool tuner_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_ACTIVATE:
        return tuner_activate(event->target);
    case UI_ACTIVATE_LONG:              /* an octave */
        if (event->target != ID_LOWER && event->target != ID_HIGHER)
            return false;
        move_tone(event->target == ID_LOWER ? -12 : 12);
        return true;
    default:
        return false;
    }
}

const struct ui_screen tuner_screen = {
    .name = "tuner", .draw = tuner_draw, .event = tuner_event,
    .tick = tuner_tick, .tick_hz = LISTEN_HZ, .keep_awake = true,
};
