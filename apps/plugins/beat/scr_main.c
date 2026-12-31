/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen: the beat, the tempo and what sets it. */
#include "beat.h"
#include "plugintexts/beat.h"

enum { ID_METER = 1, ID_PLAY, ID_TAP, ID_SLOWER, ID_FASTER };

static struct ui_ruler ruler = {
    .min = LOWEST_TEMPO, .max = HIGHEST_TEMPO, .step = 1, .mark = 1,
    .pixels = UI_SMALL ? 3 : 6,
};

/* ---- the tempo ---- */

static void draw_number(struct rect r)
{
    char digits[8];

    rb->snprintf(digits, sizeof(digits), "%d", metronome_tempo());
    /* the height of three digits, so that 99 and 100 are the same size */
    int height = ui_digits_fit(r.w, r.h, "000");
    ui_digits(rect_centered(r, r.w, height), digits, ui_colors.text,
              UI_CENTER);
}

static void draw_dial(struct rect r)
{
    struct rect dial = r;

#if UI_TOUCH
    /* slower at the left of the ruler in every language */
    bool mirrored = ui_mirror_pause();
    struct rect ruler_area = rect_cut_bottom(&r, ui_metrics.text + 8);
    int button = ui_metrics.target;
    struct rect slower = rect_cut_left(&r, button);
    struct rect faster = rect_cut_right(&r, button);
    ui_icon_button(rect_centered(slower, button, button), UI_ICON_MINUS,
                   UI_SECONDARY, ID_SLOWER);
    ui_icon_button(rect_centered(faster, button, button), UI_ICON_PLUS,
                   UI_SECONDARY, ID_FASTER);
    ui_mirror_resume(mirrored);
#else
    struct rect ruler_area = rect_cut_bottom(
        &r, UI_SMALL ? 6 : ui_metrics.text + 8);
#endif
    rect_cut_bottom(&r, ui_metrics.gap * 3 / 4);
    draw_number(rect_inset(r, ui_metrics.gap, 0));
    ruler.value = metronome_tempo();    /* practice changes it */
    ui_ruler(ruler_area, dial, &ruler);
}

static void draw_caption(struct rect r)
{
    char text[48];

    if (metronome_practising()) {
        char from[8], to[8];
        rb->snprintf(from, sizeof(from), "%d", settings.practice.from);
        rb->snprintf(to, sizeof(to), "%d", settings.practice.to);
        ui_format(text, sizeof(text), ui_tr(BEAT_PRACTICE_CAPTION), from, to);
    } else
        rb->strlcpy(text, tempo_name(metronome_tempo()), sizeof(text));
    ui_text(r, text, metronome_practising() ? ui_colors.positive
                                            : ui_colors.text_dim, UI_CENTER);
}

/* ---- the screen ---- */

static void draw_controls(struct rect r)
{
    char meter[8];
    bool running = engine_running();

    rb->snprintf(meter, sizeof(meter), "%d/%d", settings.rhythm.beats,
                 settings.rhythm.unit);
    ui_button(rect_column(r, 0, 3, ui_metrics.gap), meter, UI_SECONDARY,
              ID_METER);
    ui_icon_button(rect_column(r, 1, 3, ui_metrics.gap),
                   running ? UI_ICON_PAUSE : UI_ICON_PLAY, UI_PRIMARY,
                   ID_PLAY);
    ui_button(rect_column(r, 2, 3, ui_metrics.gap), ui_tr(BEAT_TAP),
              UI_SECONDARY, ID_TAP);
}

static const char *select_hint(void)
{
    switch (ui_focus()) {
    case ID_METER:
        return ui_tr(BEAT_METER_HINT);
    case ID_TAP:
        return ui_tr(BEAT_TAP_HINT);
    default:
        return engine_running()
               ? ui_hint_that_fits(ui_tr(BEAT_HINT_STOP), ui_tr(UI_STOP))
               : ui_hint_that_fits(ui_tr(BEAT_HINT_START), ui_tr(BEAT_START));
    }
}

/* The tempo is what the screen is about. On a tight screen the buttons, the
 * hints and a large font would leave it no more than a line's height. */
static int stage_height(int room)
{
    int height = room * 45 / 100;
    int below = 2 * ui_metrics.gap + 2 * ui_metrics.text + 8;

    if (UI_TIGHT)
        height = MIN(height, room - below -
                             ui_metrics.text * (UI_TOUCH ? 3 : 4) / 2);
    return height;
}

static void main_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(BEAT_NAME), true);
    ui_key_hint(&area, select_hint(), NULL);
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    draw_controls(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);

    struct rect stage = rect_cut_top(&area, stage_height(area.h));
    ui_fill_round(stage, ui_metrics.radius,
                  stage_background(ui_colors.surface));
    stage_draw(stage);
    if (engine_running())
        ui_animate(stage);

    rect_cut_top(&area, ui_metrics.gap / 2);
    draw_caption(rect_cut_top(&area, ui_metrics.text));
    rect_cut_top(&area, ui_metrics.gap / 2);
    ui_say_changes(area);               /* the tempo */
    draw_dial(area);
}

static void main_enter(void)
{
    metronome_keep_light();
    if (ui_focus() == 0)
        ui_set_focus(ID_PLAY);
}

/* ---- events ---- */

static void change_tempo(int tempo)
{
    metronome_set_tempo(tempo);
    ui_ruler_move(&ruler, settings.rhythm.tempo);
}

static bool turn_ruler(const struct ui_event *event)
{
    if (!ui_ruler_event(&ruler, event))
        return false;
    metronome_set_tempo(ruler.value);
    return true;
}

static void open_menu(void)
{
    static const ui_text_id entries[] = {
        BEAT_METER_ACCENTS, BEAT_PRACTICE, BEAT_PRESETS, BEAT_SOUND_LIGHT,
        BEAT_LARGE_BEAT,
    };
    static const struct ui_screen *const screens[] = {
        &meter_screen, &practice_screen, &presets_screen, &sound_screen,
        &big_screen,
    };
    const char *texts[ARRAYLEN(entries)];
    const struct ui_app_menu menu = {
        .title = ui_tr(BEAT_NAME), .entries = texts,
        .count = ARRAYLEN(entries), .help = ui_tr(BEAT_HELP),
#ifndef HAVE_SHARED_CODEC_PLUGIN_BUFFER /* else no music beside a plugin */
        .help_part = ui_tr(BEAT_HELP_MUSIC),
#else
        .help_part = "",
#endif
    };

    ui_tr_all(texts, entries, ARRAYLEN(entries));
    int chosen = ui_app_menu(&menu);

    if (chosen >= 0)
        ui_push(screens[chosen]);
}

static bool main_activate(int target)
{
    switch (target) {
    case ID_METER:
        ui_push(&meter_screen);
        return true;
    case ID_PLAY:
        metronome_toggle();
        return true;
    case ID_SLOWER:
        change_tempo(settings.rhythm.tempo - 1);
        return true;
    case ID_FASTER:
        change_tempo(settings.rhythm.tempo + 1);
        return true;
    default:
        return false;
    }
}

static bool tap(void)
{
    metronome_tap();
    ui_ruler_move(&ruler, metronome_tempo());
    return true;
}

static bool main_event(const struct ui_event *event)
{
    int faster = event->repeat > 12 ? 5 : 1;
    int far = event->target == ID_SLOWER ? -10 : 10;

    switch (event->type) {
    case UI_KEY_UP:
        change_tempo(metronome_tempo() + faster);
        return true;
    case UI_KEY_DOWN:
        change_tempo(metronome_tempo() - faster);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_TOUCH_DOWN:
        turn_ruler(event);
        /* the beat is when the finger lands, not when it lifts */
        return event->target == ID_TAP && tap();
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
        return turn_ruler(event);
    case UI_ACTIVATE_LONG:
        if (event->target != ID_SLOWER && event->target != ID_FASTER)
            return false;
        change_tempo(settings.rhythm.tempo + far);
        return true;
    case UI_ACTIVATE:
        if (event->target == ID_TAP)
            return event->y > 0 || tap();
        return main_activate(event->target);
    default:
        return false;
    }
}

const struct ui_screen main_screen = {
    .name = "main", .enter = main_enter, .draw = main_draw,
    .event = main_event,
};
