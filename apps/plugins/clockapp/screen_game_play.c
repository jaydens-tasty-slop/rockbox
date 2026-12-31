/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game: the player to move in a large block, the others under it. */
#include "clock.h"
#include "big_time.h"
#include "calendar.h"
#include "game.h"
#include "state.h"

#define TICKS_PER_SECOND 5
#define NAME_TEXT 64

enum { ID_NEXT = 1, ID_PREVIOUS, ID_PAUSE };

/* What is shown, read once for each frame. The others' times stand still. */
static struct status {
    char time[TIME_TEXT];
    int32_t move_left, move_time;       /* left: negative without a limit */
    enum game_result result;
} shown;

static struct { struct rect time, move; } places;

/* ---- reading the game ---- */

static void read_game(void)
{
    shown.result = game_result();
    shown.move_left = game_move_left();
    shown.move_time = game_move_time();
    format_time_left(shown.time, game_time_left(state.game.current));
}

static void format_move(char text[NAME_TEXT], const struct status *status)
{
    char time[TIME_TEXT];

    if (status->result == GAME_TIME_IS_OUT)
        rb->strlcpy(text, ui_tr(CLOCK_TIME_IS_OUT), NAME_TEXT);
    else if (status->result == GAME_MOVE_IS_OVER)
        rb->strlcpy(text, ui_tr(CLOCK_MOVE_IS_OVER), NAME_TEXT);
    else if (state.game.paused)
        rb->strlcpy(text, ui_tr(CLOCK_PAUSED), NAME_TEXT);
    else if (status->move_left >= 0) {
        format_time_left(time, status->move_left);
        ui_format(text, NAME_TEXT, ui_tr(CLOCK_MOVE_LEFT), time);
    } else {
        format_duration(time, status->move_time, SECONDS);
        ui_format(text, NAME_TEXT, ui_tr(CLOCK_THIS_MOVE), time);
    }
}

/* ---- drawing ---- */

/* With a large font a small screen has no room for the others and the time of
 * the move: that one goes first when it counts */
static bool shows_move(int others)
{
    return !ui_has_few_lines() || ui_is_read() || !others ||
           shown.result != GAME_GOES_ON || state.game.move_limit;
}

static int shown_others(int count)
{
    if (!ui_has_few_lines() || ui_is_read())
        return count;
    return shows_move(count) ? 0 : 1;
}

/* A name with the time under it; returns where the time is */
static struct rect draw_name_and_time(struct rect r, const char *name,
                                      ui_color name_color, const char *time,
                                      ui_color time_color)
{
    ui_text(rect_cut_top(&r, ui_metrics.text), name, name_color, UI_CENTER);
    r = rect_inset(r, 0, ui_metrics.gap / 2);
    big_time_draw(r, time, time_color, UI_CENTER);
    return r;
}

static void draw_current(struct rect r, bool with_move)
{
    char name[NAME_TEXT], shorter[NAME_TEXT], move[NAME_TEXT];
    bool is_over = shown.result != GAME_GOES_ON;
    ui_color color = is_over ? ui_colors.negative
                   : state.game.paused ? ui_colors.text : ui_colors.positive;

    ui_target(r, ID_NEXT);
    ui_fill_round(r, ui_metrics.radius,
                  ui_is_pressed(ID_NEXT)
                      ? ui_mix(ui_colors.surface_high, ui_colors.text, 15)
                      : ui_colors.surface_high);
    r = rect_inset(r, ui_metrics.gap, ui_metrics.gap / 2);
    format_move(move, &shown);
    rb->snprintf(name, sizeof(name), ui_tr(CLOCK_PLAYER_TO_MOVE),
                 state.game.current + 1);
    rb->snprintf(shorter, sizeof(shorter), ui_tr(CLOCK_PLAYER),
                 state.game.current + 1);
    places.move = rect_cut_bottom(&r, with_move ? ui_metrics.text : 0);
    if (with_move)
        ui_text(places.move, move,
                is_over ? ui_colors.negative : ui_colors.text_dim, UI_CENTER);
    places.time = draw_name_and_time(r, ui_line_that_fits(r.w, name, shorter),
                                     ui_colors.text, shown.time, color);
}

static ui_color other_color(int player)
{
    return game_time_left(player) > 0 ? ui_colors.text_dim
                                      : ui_colors.negative;
}

static void draw_only_other(struct rect r, int player)
{
    char name[NAME_TEXT], time[TIME_TEXT];

    ui_fill_round(r, ui_metrics.radius, ui_colors.surface);
    r = rect_inset(r, ui_metrics.gap, ui_metrics.gap / 2);
    rb->snprintf(name, sizeof(name), ui_tr(CLOCK_PLAYER), player + 1);
    format_time_left(time, game_time_left(player));
    draw_name_and_time(r, name, ui_colors.text_dim, time,
                       other_color(player));
}

static void draw_other(struct rect r, int player)
{
    char name[NAME_TEXT], time[TIME_TEXT];

    rb->snprintf(name, sizeof(name), ui_tr(CLOCK_PLAYER_SHORT), player + 1);
    format_time_left(time, game_time_left(player));
    if (ui_has_large_font()) {          /* both narrower, not the one over
                                         * the other */
        int width = ui_text_width(name), gap = ui_metrics.gap / 2;
        int both = width + ui_text_width(time);
        if (both > r.w - gap)
            width = width * (r.w - gap) / both;
        ui_text(rect_cut_left(&r, width), name, ui_colors.text_dim, UI_LEFT);
        rect_cut_left(&r, gap);
    } else
        ui_text(r, name, ui_colors.text_dim, UI_LEFT);
    ui_text(r, time, other_color(player), UI_RIGHT);
}

static int other_columns(int count)
{
    return count <= 3 ? 1 : count <= 6 || UI_SMALL ? 2 : 3;
}

static int others_height(int count, int room)
{
    int columns = other_columns(count);
    int rows = (count + columns - 1) / columns;

    return count == 1 && !ui_has_few_lines() ? room * 35 / 100
                      : rows * (ui_metrics.text + (UI_SMALL ? 1 : 6));
}

static void draw_others(struct rect r, const int *players, int count)
{
    int columns = other_columns(count);
    int rows = (count + columns - 1) / columns;

    if (count == 1 && !ui_has_few_lines()) {
        draw_only_other(r, players[0]);
        return;
    }
    for (int i = 0; i < count; i++) {
        struct rect column = rect_column(r, i / rows, columns,
                                         2 * ui_metrics.gap);
        draw_other(rect_row(column, i % rows, rows, 0), players[i]);
    }
}

/* The player to move is a button as well: on to the next */
static void draw_buttons(struct rect *area)
{
    const char *pause = ui_tr(state.game.paused ? CLOCK_RESUME : CLOCK_PAUSE);

    ui_key_hint(area, ui_tr(UI_NEXT), pause);
    if (UI_TOUCH) {
        struct rect row = ui_cut_buttons(area);
        ui_button(rect_column(row, 0, 2, ui_metrics.gap),
                  ui_tr(CLOCK_PREVIOUS), UI_SECONDARY, ID_PREVIOUS);
        ui_button(rect_column(row, 1, 2, ui_metrics.gap), pause,
                  state.game.paused ? UI_PRIMARY : UI_SECONDARY, ID_PAUSE);
    }
    rect_cut_bottom(area, ui_metrics.gap);
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    int others[MAX_PLAYERS], count = game_other_players(others);

    ui_header(&area, ui_tr(CLOCK_GAME_CLOCK), true);
    draw_buttons(&area);
    bool with_move = shows_move(count);
    count = shown_others(count);
    if (count) {
        draw_others(rect_cut_bottom(&area, others_height(count, area.h)),
                    others, count);
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    draw_current(area, with_move);
}

static void tick(void)
{
    struct status before = shown;
    char move_before[NAME_TEXT], move_now[NAME_TEXT];

    read_game();
    if (shown.result != before.result) {
        ui_redraw();
        return;
    }
    big_time_redraw(places.time, before.time, shown.time, UI_CENTER);
    format_move(move_before, &before);
    format_move(move_now, &shown);
    if (rb->strcmp(move_before, move_now))
        ui_redraw_rect(places.move);
}

static void enter(void)
{
    ui_set_tick_rate(game_is_running() ? TICKS_PER_SECOND : 0);
    read_game();
}

/* ---- events ---- */

static void pause_or_resume(void)
{
    game_pause(!state.game.paused);
    ui_set_tick_rate(game_is_running() ? TICKS_PER_SECOND : 0);
}

static void delete_player(void)
{
    if (ui_confirm(ui_tr(CLOCK_DELETE_PLAYER_ASK)) && !game_delete_player())
        game_show_setup();
}

static void start_new_game(void)
{
    if (!ui_confirm(ui_tr(CLOCK_NEW_GAME_ASK)))
        return;
    game_prepare(state.game.players, state.game.total, state.game.move_limit);
    game_show_setup();
}

static void open_menu(void)
{
    static const ui_text_id entries[] = {
        CLOCK_RESTART_MOVE, CLOCK_DELETE_PLAYER, CLOCK_SET_MOVE_TIME,
        CLOCK_SET_TOTAL_TIME, LANG_CHESSBOX_MENU_NEW_GAME,
    };
    static void (*const chosen_actions[])(void) = {
        game_restart_move, delete_player, game_edit_move_limit,
        game_edit_time_left, start_new_game,
    };
    int chosen = clock_menu(CLOCK_GAME_CLOCK, entries, ARRAYLEN(entries));

    if (chosen >= 0)
        chosen_actions[chosen]();
}

static void activate(int target)
{
    if (target == ID_PAUSE)
        pause_or_resume();
    else
        game_turn(target == ID_PREVIOUS ? -1 : 1);
}

static bool act(const struct ui_event *event)
{
    if (event->type == ui_onward_key()) {
        if (event->repeat == 0)
            pause_or_resume();
        return true;
    }
    switch (event->type) {
    case UI_KEY_SELECT:
        game_turn(1);
        return true;
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        if (event->repeat == 0)
            game_turn(event->type == UI_KEY_UP ? 1 : -1);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

static bool event(const struct ui_event *event)
{
    if (!act(event))
        return false;
    read_game();
    return true;
}

void game_show_play(void)
{
    static const struct ui_screen game_play_screen = {
        .name = "game-play", .enter = enter, .draw = draw, .event = event,
        .tick = tick,
    };

    ui_replace(&game_play_screen);
}
