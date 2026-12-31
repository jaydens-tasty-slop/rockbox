/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A new game: the players and their time. And the two values that can be
 * changed while it is played, each on a screen of its own. */
#include "clock.h"
#include "game.h"
#include "state.h"
#include "lib/wheel_row.h"

/* In the order Right goes through them */
enum { ID_PLAYERS = 1, ID_TOTAL, ID_MOVE = ID_TOTAL + 2,
       ID_LAST_WHEEL = ID_MOVE + 1 };

/* Of each time the wheel with its minutes; the seconds follow */
enum { WHEEL_PLAYERS, WHEEL_TOTAL, WHEEL_MOVE = WHEEL_TOTAL + 2,
       WHEEL_COUNT = WHEEL_MOVE + 2 };

/* ---- a time on two wheels ---- */

static int32_t wheels_time(int first)
{
    return wheels[first].value * CS_PER_MINUTE +
           wheels[first + 1].value * CS_PER_SECOND;
}

static void set_wheels_time(int first, int32_t value)
{
    wheels[first].value = value / CS_PER_MINUTE;
    wheels[first + 1].value = value % CS_PER_MINUTE / GAME_TIME_STEP * 10;
}

static void set_up_time(int first, int first_id, int32_t value)
{
    wheel_set_up(first, first_id, 0, GAME_LONGEST_TIME / CS_PER_MINUTE);
    wheel_set_up_digits(first + 1, first_id + 1, 50);
    wheels[first + 1].step = 10;
    set_wheels_time(first, value);
}

static void limit_time(int first, int32_t least, int32_t most)
{
    int32_t value = wheels_time(first);

    if (value < least)
        set_wheels_time(first, least);
    else if (value > most)
        set_wheels_time(first, most);
}

/* ---- a new game ---- */

static void draw_label(struct rect r, const char *name, const char *note)
{
    /* 0:00 says it as well */
    if (note && (r.h >= 2 * ui_metrics.text || !ui_has_few_lines() ||
                 ui_is_read())) {
        r = rect_centered(r, r.w, 2 * ui_metrics.text);
        ui_text(rect_cut_bottom(&r, ui_metrics.text), note,
                ui_colors.text_dim, UI_LEFT);
    }
    ui_text(r, name, ui_colors.text, UI_LEFT);
}

/* Of a row, so that all three names fit */
static int label_width(struct rect r)
{
    static const ui_text_id names[] = {
        CLOCK_PLAYERS, CLOCK_TOTAL_TIME, CLOCK_MOVE_TIME
    };
    int width = r.w * 4 / 10;

    for (unsigned i = 0; i < ARRAYLEN(names); i++)
        width = MAX(width, ui_text_width(ui_tr(names[i])) + ui_metrics.gap);
    return MIN(width, r.w / 2);
}

static void draw_wheel_row(struct rect r, int name_id, const char *note,
                           int first, int count)
{
    const char *name = ui_tr(name_id);

    ui_name(wheels[first].id, name);
    if (count > 1)
        ui_name(wheels[first + 1].id, "Seconds");
    draw_label(rect_cut_left(&r, label_width(r)), name, note);
    wheel_row_draw(r, &wheels[first], count, ":");
}

static const char *move_note(void)
{
    return wheels_time(WHEEL_MOVE) ? NULL : ui_tr(CLOCK_NO_LIMIT);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    int gap = ui_metrics.gap / 2;

    ui_header(&area, ui_tr(CLOCK_GAME_CLOCK), true);
    wheels_done_draw(&area, ui_tr(CLOCK_START), UI_POSITIVE);
    draw_wheel_row(rect_row(area, 0, 3, gap), CLOCK_PLAYERS, NULL,
                   WHEEL_PLAYERS, 1);
    draw_wheel_row(rect_row(area, 1, 3, gap), CLOCK_TOTAL_TIME, NULL,
                   WHEEL_TOTAL, 2);
    draw_wheel_row(rect_row(area, 2, 3, gap), CLOCK_MOVE_TIME, move_note(),
                   WHEEL_MOVE, 2);
}

static bool turn_wheels(const struct ui_event *event)
{
    if (!wheel_row_event(wheels, WHEEL_COUNT, event))
        return false;
    limit_time(WHEEL_TOTAL, GAME_TIME_STEP, GAME_LONGEST_TIME);
    limit_time(WHEEL_MOVE, 0, wheels_time(WHEEL_TOTAL));
    return true;
}

static bool event(const struct ui_event *event)
{
    if (turn_wheels(event) ||
        step_through_fields(event, ID_PLAYERS, ID_LAST_WHEEL))
        return true;
    if (wheels_done_event(event, ID_LAST_WHEEL)) {
        game_prepare(wheels[WHEEL_PLAYERS].value, wheels_time(WHEEL_TOTAL),
                     wheels_time(WHEEL_MOVE));
        game_start();
        game_show_play();
        return true;
    }
    if (event->type != UI_KEY_MENU)
        return false;
    clock_menu(CLOCK_GAME_CLOCK, NULL, 0);
    return true;
}

static const struct ui_screen game_setup_screen = {
    .name = "game", .draw = draw, .event = event,
};

static void set_up_wheels(void)
{
    wheel_set_up(WHEEL_PLAYERS, ID_PLAYERS, 1, MAX_PLAYERS);
    wheels[WHEEL_PLAYERS].value = state.game.players;
    set_up_time(WHEEL_TOTAL, ID_TOTAL, state.game.total);
    set_up_time(WHEEL_MOVE, ID_MOVE, state.game.move_limit);
}

void game_show_setup(void)
{
    set_up_wheels();
    ui_replace(&game_setup_screen);
    ui_set_focus(ID_PLAYERS);
}

void game_open(void)
{
    set_up_wheels();
    ui_push(&game_setup_screen);
    ui_set_focus(ID_PLAYERS);
    if (state.game.started)
        game_show_play();
}

/* ---- one value of a game that is played, on the wheels of the total ---- */

static const struct edit {
    ui_text_id title;
    void (*use)(int32_t value);
} edit_move = { CLOCK_TIME_PER_MOVE, game_set_move_limit },
  edit_left = { CLOCK_TIME_LEFT, game_set_time_left };

static const struct edit *edited;

static void draw_edit(void)
{
    struct rect area = ui_screen_area();
    bool is_unlimited = edited == &edit_move &&
                        !wheels_time(WHEEL_TOTAL);

    ui_header(&area, ui_tr(edited->title), false);
    wheels_done_draw(&area, ui_tr(CLOCK_KEY_SET), UI_PRIMARY);
    ui_name(ID_TOTAL, "Minutes");
    ui_name(ID_TOTAL + 1, "Seconds");
    wheel_row_draw(rect_cut_top(&area, area.h * 7 / 10),
                   &wheels[WHEEL_TOTAL], 2, ":");
    if (is_unlimited)
        ui_text(area, ui_tr(CLOCK_NO_LIMIT), ui_colors.text_dim, UI_CENTER);
}

static bool edit_event(const struct ui_event *event)
{
    if (wheel_row_event(&wheels[WHEEL_TOTAL], 2, event)) {
        limit_time(WHEEL_TOTAL, 0, GAME_LONGEST_TIME);
        return true;
    }
    if (step_through_fields(event, ID_TOTAL, ID_TOTAL + 1))
        return true;
    if (!wheels_done_event(event, ID_LAST_WHEEL))
        return false;
    edited->use(wheels_time(WHEEL_TOTAL));
    ui_pop();
    return true;
}

static void open_edit(const struct edit *edit, int32_t value)
{
    static const struct ui_screen game_edit_screen = {
        .name = "game-edit", .draw = draw_edit, .event = edit_event,
    };

    edited = edit;
    set_up_time(WHEEL_TOTAL, ID_TOTAL, value);
    ui_push(&game_edit_screen);
    ui_set_focus(ID_TOTAL);
}

void game_edit_move_limit(void)
{
    open_edit(&edit_move, state.game.move_limit);
}

void game_edit_time_left(void)
{
    int32_t left = game_time_left(state.game.current);

    /* the next step up, so that setting it at once takes nothing away */
    open_edit(&edit_left, left + GAME_TIME_STEP - 1);
}
