/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is played: the players and the rules, for darts and for any other
 * game. */
#include "score.h"

enum { ID_START = 1, ID_SETTINGS };

static struct darts_rules darts_rules;
static struct game_rules game_rules;

/* ---- the players, for both ---- */

static void write_players(char *value, size_t size, int count)
{
    rb->snprintf(value, size, "%d", count);
}

/* ---- darts ---- */

static void read_darts_players(char *value, size_t size)
{
    write_players(value, size, darts_rules.players);
}

static void change_darts_players(void)
{
    names_open(&state.darts_names, &darts_rules.players, false);
}

static void read_start(char *value, size_t size)
{
    rb->snprintf(value, size, "%d", darts_rules.start);
}

static void change_start(void)
{
    darts_rules.start = darts_rules.start == 701 ? 301
                                                 : darts_rules.start + 200;
}

static void read_legs(char *value, size_t size)
{
    int legs = darts_rules.legs_to_win;

    rb->snprintf(value, size, ui_plural(TABLETOP_LEGS, legs), legs);
}

static void change_legs(void)
{
    darts_rules.legs_to_win = darts_rules.legs_to_win % MOST_LEGS + 1;
}

static void read_checkout(char *value, size_t size)
{
    rb->strlcpy(value, ui_tr(darts_rules.any_checkout ? TABLETOP_ANY_DART
                                                      : TABLETOP_DOUBLE),
                size);
}

static void change_checkout(void)
{
    darts_rules.any_checkout = !darts_rules.any_checkout;
}

static const struct setting darts_settings[] = {
    { TABLETOP_PLAYERS, read_darts_players, change_darts_players },
    { TABLETOP_START_FROM, read_start, change_start },
    { TABLETOP_FIRST_TO, read_legs, change_legs },
    { TABLETOP_FINISH, read_checkout, change_checkout },
};

static void start_darts(void)
{
    darts_start(&state.darts, darts_rules);
    state.darts_is_on = 1;
    ui_pop();
    darts_play_open();
}

/* ---- any other game ---- */

static void read_game_players(char *value, size_t size)
{
    write_players(value, size, game_rules.players);
}

static void change_game_players(void)
{
    names_open(&state.game_names, &game_rules.players, false);
}

static void read_target(char *value, size_t size)
{
    if (game_rules.target)
        rb->snprintf(value, size, "%d", game_rules.target);
    else
        rb->strlcpy(value, ui_tr(TABLETOP_NO_TARGET), size);
}

static void set_target(int target)
{
    game_rules.target = target;
}

static void change_target(void)
{
    static const struct number_question question = {
        .player = -1, .title = TABLETOP_TARGET_SCORE,
        .detail = TABLETOP_ZERO_FOR_NONE, .most = MAX_AMOUNT,
        .actions = { { TABLETOP_SET, TABLETOP_SET_NUMBER, set_target } },
        .action_count = 1,
    };

    number_open(&question);
}

static void read_winner(char *value, size_t size)
{
    rb->strlcpy(value, ui_tr(game_rules.lowest_wins ? TABLETOP_LOWEST
                                                    : TABLETOP_HIGHEST),
                size);
}

static void change_winner(void)
{
    game_rules.lowest_wins = !game_rules.lowest_wins;
}

static const struct setting game_settings[] = {
    { TABLETOP_PLAYERS, read_game_players, change_game_players },
    { TABLETOP_TARGET, read_target, change_target },
    { TABLETOP_WHO_WINS, read_winner, change_winner },
};

static void start_game(void)
{
    game_start(&state.game, game_rules);
    state.game_is_on = 1;
    ui_pop();
    game_play_open();
}

/* ---- the screen ---- */

static const struct setup {
    ui_text_id title;
    const struct setting *settings;
    int count;
    void (*start)(void);
} darts_setup = { TABLETOP_NEW_MATCH, darts_settings,
                  ARRAYLEN(darts_settings), start_darts },
  game_setup = { TABLETOP_NEW_GAME, game_settings, ARRAYLEN(game_settings),
                 start_game };

static const struct setup *shown;

static void draw(void)
{
    struct rect area = ui_screen_area();

    /* where the rows need all the height Start is in the header */
    ui_header_action(&area, ui_tr(shown->title), !UI_TIGHT_TOUCH,
                     UI_TIGHT_TOUCH ? UI_ICON_PLAY : UI_ICON_NONE, ID_START);
    if (UI_TIGHT_TOUCH)
        ui_name(ID_START, ui_tr(TABLETOP_START));
    else
        ui_button(ui_cut_button_row(&area), ui_tr(TABLETOP_START), UI_PRIMARY,
                  ID_START);
    settings_draw(area, shown->settings, shown->count, ID_SETTINGS);
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        score_menu(ui_tr(TABLETOP_SCOREBOARD), NULL, 0);
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_START)
        shown->start();
    else
        shown->settings[event->target - ID_SETTINGS].change();
    state_changed();
    return true;
}

static void open_setup(const struct setup *setup)
{
    static const struct ui_screen setup_screen = {
        .name = "setup", .draw = draw, .event = event,
    };

    shown = setup;
    ui_push(&setup_screen);
    ui_set_focus(ID_START);
}

void darts_setup_open(void)
{
    darts_rules = state.darts.rules;
    open_setup(&darts_setup);
}

void game_setup_open(void)
{
    game_rules = state.game.rules;
    open_setup(&game_setup);
}

void darts_open(void)
{
    if (state.darts_is_on)
        darts_play_open();
    else
        darts_setup_open();
}

void game_open(void)
{
    if (state.game_is_on)
        game_play_open();
    else
        game_setup_open();
}
