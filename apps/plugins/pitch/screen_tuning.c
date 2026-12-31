/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen: a dial each for the speed and the pitch, and what is
 * between them. */
#include "pitch.h"
#include "dials.h"
#include "loop.h"
#include "rows.h"
#include "saved.h"

/* From the top of the screen down: rows_event() goes by it */
enum {
    ID_SPEED = 1, ID_SPEED_DOWN, ID_SPEED_UP,
    ID_LOCK, ID_QUICK, ID_RESET = ID_QUICK + 3,
    ID_PITCH, ID_PITCH_DOWN, ID_PITCH_UP,
    ID_NUDGE_DOWN, ID_LOOP, ID_NUDGE_UP,
};

#define WATCH_HZ    10                  /* for a nudge button to be held */
#define HELD_REPEAT 4                   /* from here on in large steps */

/* ---- common values ---- */

/* `name` NULL: normal */
static const struct { const char *name; int speed; } speeds[] = {
    { "0.5x", 50 * PERCENT }, { "0.75x", 75 * PERCENT },
    { "0.9x", 90 * PERCENT }, { NULL, NORMAL },
    { "1.25x", 125 * PERCENT }, { "1.5x", 150 * PERCENT },
    { "2x", 200 * PERCENT },
};
static const struct { ui_text_id name; int cents; } shifts[] = {
    { PITCH_OCTAVE_UP, OCTAVE }, { PITCH_2_SEMITONES_UP, 2 * SEMITONE },
    { PITCH_1_SEMITONE_UP, SEMITONE }, { LANG_NORMAL, 0 },
    { PITCH_1_SEMITONE_DOWN, -SEMITONE },
    { PITCH_2_SEMITONES_DOWN, -2 * SEMITONE }, { PITCH_OCTAVE_DOWN, -OCTAVE },
};
/* The ones with a button, in speeds[] */
static const int quick[] = { 1, 2, 4 };

#define SPEED_TEXT 8

static const char *speed_name(char text[SPEED_TEXT], int index)
{
    if (!speeds[index].name)
        return ui_tr(LANG_NORMAL);
    rb->strlcpy(text, speeds[index].name, SPEED_TEXT);
    ui_number_signs(text);
    return text;
}

static void choose_speed(void)
{
    char texts[ARRAYLEN(speeds)][SPEED_TEXT];
    const char *names[ARRAYLEN(speeds)];
    int selected = 3;

    for (int i = 0; i < (int)ARRAYLEN(speeds); i++) {
        names[i] = speed_name(texts[i], i);
        if (speeds[i].speed == tuning.speed)
            selected = i;
    }
    int chosen = ui_choose(ui_tr(PITCH_SPEED), names, ARRAYLEN(names),
                           selected);
    if (chosen >= 0)
        set_dial(DIAL_SPEED, speeds[chosen].speed);
}

static void choose_pitch(void)
{
    const char *names[ARRAYLEN(shifts)];
    int selected = 3, cents = cents_from_pitch(tuning.pitch);

    for (int i = 0; i < (int)ARRAYLEN(shifts); i++) {
        names[i] = ui_tr(shifts[i].name);
        if (shifts[i].cents == cents)
            selected = i;
    }
    int chosen = ui_choose(ui_tr(PITCH_PITCH), names, ARRAYLEN(names),
                           selected);
    if (chosen < 0)
        return;
    cents = shifts[chosen].cents;
    set_dial(DIAL_PITCH, is_in_cents(DIAL_PITCH) ? cents
                                                 : pitch_from_cents(cents));
}

/* ---- together or apart ---- */

static bool allow_stretch(void)
{
    if (player_can_stretch())
        return true;
    if (!ui_confirm(ui_tr(PITCH_ALLOW_STRETCH)))
        return false;
    if (player_allow_stretch(true))
        return true;
    ui_toast(ui_tr(PITCH_NO_MEMORY));
    return false;
}

static void toggle_lock(void)
{
    hold_nudge(0);
    if (!tuning.apart && !allow_stretch())
        return;
    tuning_set_apart(&tuning, !tuning.apart);
    tuning_changed();
    move_rulers();
    ui_toast(ui_tr(tuning.apart ? PITCH_NOW_APART : PITCH_NOW_TOGETHER));
}

static void reset(void)
{
    hold_nudge(0);
    tuning_reset(&tuning);
    tuning_changed();
    move_rulers();
    ui_say("Normal");
}

/* ---- drawing ---- */

static bool reset_has_button(void)
{
    return !UI_TOUCH && !tuning_is_normal(&tuning);
}

static int quick_width(void)
{
    return ui_text_width("0.75x") + 2 * ui_metrics.gap + 2;
}

/* The others are in the list that Select opens */
static void draw_quick_choices(struct rect r)
{
    int count = ARRAYLEN(quick), step = 1;
    bool mirrored = ui_mirror_pause();  /* slow to fast, as on the ruler */

    if (HAS_NARROW_ROWS && r.w / count < quick_width()) {
        step = r.w / 2 < quick_width() ? count : 2;     /* one, or two */
        count = (count + step - 1) / step;
    }
    for (int i = 0; i < count; i++) {
        int index = i * step;
        char text[SPEED_TEXT];
        bool is_set = tuning.speed == speeds[quick[index]].speed;

        ui_button(rect_column(r, i, count, ui_metrics.gap / 2),
                  speed_name(text, quick[index]),
                  is_set ? UI_PRIMARY : UI_SECONDARY, ID_QUICK + index);
    }
    ui_mirror_resume(mirrored);
}

/* The library's lock with its shackle lifted out on one side */
static void draw_open_lock(struct rect r)
{
    static const struct ui_stroke open_lock[] = {
        { 22, 46, 78, 46 }, { 78, 46, 78, 86 }, { 78, 86, 22, 86 },
        { 22, 86, 22, 46 },
        { 68, 46, 68, 24 }, { 68, 24, 62, 12 }, { 62, 12, 50, 7 },
        { 50, 7, 38, 12 }, { 38, 12, 32, 24 }, { 32, 24, 32, 32 },
    };
    int size = MIN(r.h * 3 / 5, ui_metrics.icon * 3 / 2);

    ui_strokes(rect_centered(r, size, size), open_lock, ARRAYLEN(open_lock),
               2, ui_colors.text);
}

static void draw_lock(struct rect r)
{
    ui_spoken_state(r, !tuning.apart);
    if (!tuning.apart) {
        ui_icon_button(r, UI_ICON_LOCK, UI_PRIMARY, ID_LOCK);
        return;
    }
    ui_icon_button(r, UI_ICON_NONE, UI_SECONDARY, ID_LOCK);
    draw_open_lock(r);
}

/* The lock, and quick choices where there is room */
static void draw_middle(struct rect r)
{
    if (reset_has_button()) {
        ui_icon_button(rect_cut_right(&r, r.h * 3 / 2), UI_ICON_UNDO,
                       UI_SECONDARY, ID_RESET);
        rect_cut_right(&r, ui_metrics.gap);
    }
    if (UI_SMALL) {
        const char *name = ui_tr(tuning.apart ? PITCH_APART : PITCH_TOGETHER);
        if (ui_line_that_fits(r.w - 2 * ui_metrics.gap, name, NULL))
            ui_button(r, name, UI_SECONDARY, ID_LOCK);
        else
            draw_lock(r);
        return;
    }
    draw_lock(rect_cut_left(&r, r.h));
    rect_cut_left(&r, ui_metrics.gap);
    draw_quick_choices(r);
}

static void draw_nudge(struct rect r, int direction, int id)
{
    char label[8];
    int room = r.w - 2 * ui_metrics.gap;

    /* "+" is the wider sign: both have the number, or neither has it */
    rb->snprintf(label, sizeof(label), "+%d%%", NUDGE_PERCENT);
    if (ui_line_that_fits(room, label, NULL))
        rb->snprintf(label, sizeof(label), "%+d%%", direction * NUDGE_PERCENT);
    else
        rb->strlcpy(label, direction < 0 ? "-" : "+", sizeof(label));
    ui_button(r, label,
              nudge_direction() == direction ? UI_PRIMARY : UI_SECONDARY, id);
}

static void draw_bottom(struct rect r)
{
    int side = HAS_NARROW_ROWS ? r.w * 2 / 7 : r.w / 4;
    int loop_width = r.w - 2 * side - 4 * ui_metrics.gap;
    const char *loop = ui_tr(PITCH_A_B_REPEAT);
    bool mirrored = ui_mirror_pause();  /* slower is at the left */

    if (UI_SMALL || ui_text_width(loop) > loop_width)
        loop = "A-B";

    draw_nudge(rect_cut_left(&r, side), -1, ID_NUDGE_DOWN);
    draw_nudge(rect_cut_right(&r, side), 1, ID_NUDGE_UP);
    ui_button(rect_inset(r, ui_metrics.gap, 0),
              loop_is_on() ? ui_tr(PITCH_A_B_IS_ON) : loop,
              loop_is_on() ? UI_POSITIVE : UI_SECONDARY, ID_LOOP);
    ui_mirror_resume(mirrored);
}

static const char *select_hint(void)
{
    switch (ui_focus()) {
    case ID_SPEED:
    case ID_PITCH:
        return ui_tr(PITCH_LIST);
    case ID_LOCK:
        return ui_tr(tuning.apart ? PITCH_LOCK : PITCH_UNLOCK);
    case ID_RESET:
        return ui_tr(PITCH_RESET);
    case ID_LOOP:
        return ui_tr(UI_OPEN);
    case ID_NUDGE_DOWN:
    case ID_NUDGE_UP:
        return ui_tr(PITCH_HOLD);
    default:
        return ui_tr(PITCH_SET);
    }
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    int row = UI_TOUCH ? ui_metrics.text + 18 : ui_metrics.button;
    int gap = UI_SMALL ? 3 : ui_metrics.gap - 2;

    if (HAS_NARROW_ROWS)                /* the dials need it more */
        row = MIN(row, ui_metrics.text + (UI_SMALL ? 2 : 12));

    /* beside the reset button, or with a large font, there is less room */
    bool is_short = !tuning_is_normal(&tuning) || ui_is_crowded();
    ui_header_action(&area, ui_tr(UI_TOUCH && is_short ? PITCH_PITCH
                                                       : PITCH_NAME), true,
                     tuning_is_normal(&tuning) ? UI_ICON_NONE : UI_ICON_UNDO,
                     ID_RESET);
    if (!ui_has_few_lines())
        ui_key_hint(&area, select_hint(), ui_tr(UI_NEXT));
    rect_cut_bottom(&area, UI_TOUCH ? 0 : gap);
    draw_bottom(rect_cut_bottom(&area, row));
    rect_cut_bottom(&area, gap);

    int card = (area.h - row - 2 * gap) / 2;
    draw_dial(rect_cut_top(&area, card), DIAL_SPEED, ID_SPEED);
    draw_dial(rect_cut_bottom(&area, card), DIAL_PITCH, ID_PITCH);
    draw_middle(rect_centered(area, area.w, row));
}

/* ---- a held nudge ---- */

static int nudge_button_down(void)
{
    return ui_is_pressed(ID_NUDGE_DOWN) ? -1
         : ui_is_pressed(ID_NUDGE_UP) ? 1 : 0;
}

/* Only the nudges need the tick: keys that may move the focus start it, and
 * it ends by itself */
static void watch_nudges(void)
{
    bool is_near = ui_focus() == ID_NUDGE_DOWN || ui_focus() == ID_NUDGE_UP;

    ui_set_tick_rate(is_near || nudge_direction() ? WATCH_HZ : 0);
}

/* A button stops looking pressed when it has been held for a while, so a
 * nudge goes on until nothing is held at all */
static void tick(void)
{
    if (nudge_button_down())
        hold_nudge(nudge_button_down());
    else if (nudge_direction() && rb->button_status() == BUTTON_NONE)
        hold_nudge(0);
    watch_nudges();
}

/* ---- events ---- */

static void open_menu(void)
{
    enum { UNITS, STEPS, LOOP };
    const char *const entries[] = {
        [UNITS] = ui_tr(player_shows_semitones() ? PITCH_IN_PERCENT
                                                : PITCH_IN_SEMITONES),
        [STEPS] = ui_tr(saved.fine_steps ? PITCH_LARGE_STEPS
                                          : PITCH_FINE_STEPS),
        [LOOP] = ui_tr(PITCH_A_B_REPEAT),
    };

    switch (pitch_menu(entries, ARRAYLEN(entries))) {
    case UNITS:
        player_show_semitones(!player_shows_semitones());
        set_units();
        break;
    case STEPS:
        saved.fine_steps = !saved.fine_steps;
        set_units();
        break;
    case LOOP:
        ui_push(&loop_screen);
        break;
    }
}

static void activate(int target, bool is_held)
{
    switch (target) {
    case ID_SPEED:
        choose_speed();
        break;
    case ID_PITCH:
        choose_pitch();
        break;
    case ID_SPEED_DOWN:
    case ID_SPEED_UP:
        step_dial(DIAL_SPEED, target == ID_SPEED_UP ? 1 : -1, is_held);
        break;
    case ID_PITCH_DOWN:
    case ID_PITCH_UP:
        step_dial(DIAL_PITCH, target == ID_PITCH_UP ? 1 : -1, is_held);
        break;
    case ID_LOCK:
        toggle_lock();
        break;
    case ID_RESET:
        reset();
        break;
    case ID_LOOP:
        ui_push(&loop_screen);
        break;
    case ID_NUDGE_DOWN:
    case ID_NUDGE_UP:
        hold_nudge(0);
        ui_toast(ui_tr(PITCH_HOLD_TO_NUDGE));
        break;
    default:
        set_dial(DIAL_SPEED, speeds[quick[target - ID_QUICK]].speed);
        break;
    }
}

static bool activate_long(int target)
{
    switch (target) {
    case ID_NUDGE_DOWN:
    case ID_NUDGE_UP:
        return true;                    /* tick() sees it let go */
    case ID_SPEED_DOWN:
    case ID_SPEED_UP:
    case ID_PITCH_DOWN:
    case ID_PITCH_UP:
        activate(target, true);
        return true;
    default:
        return false;
    }
}

static bool turn_with_keys(const struct ui_event *event)
{
    int direction = event->type == UI_KEY_UP ? 1 : -1;
    bool is_held = event->repeat >= HELD_REPEAT;

    if (event->type != UI_KEY_UP && event->type != UI_KEY_DOWN)
        return false;
    if (ui_focus() != ID_SPEED && ui_focus() != ID_PITCH)
        return false;
    if (event->repeat == 0 || is_held)
        step_dial(ui_focus() == ID_SPEED ? DIAL_SPEED : DIAL_PITCH, direction,
                  is_held);
    return true;
}

/* Up and Down turn a dial, and Right and Left go through everything */
static bool direction_key(const struct ui_event *event)
{
    const struct key_row rows[] = {
        { ID_SPEED, ID_SPEED }, { ID_LOCK, ID_LOCK }, { ID_PITCH, ID_PITCH },
        { ID_NUDGE_DOWN, ui_mirrored ? ID_NUDGE_UP : ID_NUDGE_DOWN },
    };

    ui_set_tick_rate(WATCH_HZ);
    return turn_with_keys(event) || rows_event(rows, ARRAYLEN(rows), event);
}

static bool event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target, false);
        return true;
    case UI_ACTIVATE_LONG:
        return activate_long(event->target);
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        return direction_key(event);
    case UI_TOUCH_DOWN:
        tick();                         /* a nudge starts at once */
        return turn_with_finger(event);
    default:
        return turn_with_finger(event);
    }
}

static void enter(void)
{
    set_units();
    if (ui_focus() == 0)
        ui_set_focus(ID_SPEED);
}

const struct ui_screen tuning_screen = {
    .name = "tuning", .enter = enter, .draw = draw, .event = event,
    .tick = tick,
};
