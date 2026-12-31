/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The score of any game: a row for each player, with minus and plus by
 * touch. */
#include "score.h"

enum { ID_PLAYERS = 1, ID_LESS = 20, ID_MORE = 40, ID_AMOUNTS = 60,
       ID_ROUND = 70, ID_UNDO };

static int asked_player;                /* whose points are typed */

/* ---- drawing ---- */

/* Shorter with a large font */
static void write_round(char *text, size_t size, int round)
{
    rb->snprintf(text, size, ui_tr(TABLETOP_ROUND), 10);
    bool is_wide = ui_text_width(text) > LCD_WIDTH * 35 / 100;

    rb->snprintf(text, size, ui_tr(UI_TOUCH && is_wide ? TABLETOP_ROUND_SHORT
                                                       : TABLETOP_ROUND),
                 round);
}

/* The star says who it is: the header is too narrow for a name */
static void write_title(char *text, size_t size)
{
    unsigned winners = game_winners(&state.game);

    if (!winners)
        write_round(text, size, state.game.table.round);
    else
        rb->strlcpy(text, ui_tr(winners & (winners - 1) ? TABLETOP_DRAW
                                                        : TABLETOP_WINNER),
                    size);
}

static bool leads(int player)
{
    return game_leaders(&state.game) & 1u << player;
}

/* A star before the name says who leads. Where it would cut the name, the
 * colour of the score has to do. */
static void draw_name(struct rect r, int player)
{
    char shown[NAME_SIZE];
    const char *name = player_name(shown, &state.game_names, player);
    int size = ui_metrics.icon * 3 / 4, space = ui_metrics.gap / 2;
    bool has_room = !UI_TIGHT_TOUCH ||
                    ui_line_that_fits(r.w - size - space, name, "")[0];

    if (leads(player) && has_room) {
        struct rect star = rect_cut_left(&r, size);
        ui_icon(star, UI_ICON_STAR, ui_colors.accent);
        ui_spoken(star, "Top");
        rect_cut_left(&r, space);
    }
    ui_text(r, name, ui_colors.text, UI_LEFT);
}

static void draw_score(struct rect r, int player, enum ui_align align)
{
    char digits[12];
    int height;

    rb->snprintf(digits, sizeof(digits), "%ld",
                 (long)state.game.table.scores[player]);
    height = ui_digits_fit(r.w, r.h, digits);
    ui_digits(rect_centered(r, r.w, height), digits,
              leads(player) ? ui_colors.accent : ui_colors.text, align);
}

/* What came in this round, once there is more than one: cut off the right,
 * at the bottom */
static void draw_gain(struct rect *r, int player)
{
    int gained = state.game.table.this_round[player];
    char text[12];

    if (!gained || state.game.table.round == 1)
        return;
    rb->snprintf(text, sizeof(text), "%+d", gained);
    struct rect column = rect_cut_right(r, ui_text_width(text) + 2);
    ui_text(rect_cut_bottom(&column, ui_metrics.text), text,
            ui_colors.text_dim, UI_RIGHT);
}

/* The score is under the name where the row is high enough, so that it can
 * be large, and beside it where there are many players */
static void draw_name_and_score(struct rect r, int player)
{
    if (r.h < ui_metrics.text * 5 / 2) {
        draw_score(rect_inset(rect_cut_right(&r, r.w * 38 / 100), 0,
                              r.h / 6), player, UI_RIGHT);
        draw_name(r, player);
        return;
    }
    r = rect_inset(r, 0, ui_metrics.gap / 2);
    draw_name(rect_cut_top(&r, ui_metrics.text), player);
    draw_gain(&r, player);
    draw_score(rect_inset(r, 0, ui_metrics.gap / 4), player, UI_LEFT);
}

static void draw_player(struct rect r, int player)
{
    int id = ID_PLAYERS + player;
    int button = MIN(r.h, ui_metrics.target);

    if (UI_TOUCH) {
        ui_icon_button(rect_centered(rect_cut_left(&r, button), button,
                                     button), UI_ICON_MINUS, UI_SECONDARY,
                       ID_LESS + player);
        ui_icon_button(rect_centered(rect_cut_right(&r, button), button,
                                     button), UI_ICON_PLUS, UI_SECONDARY,
                       ID_MORE + player);
        r = rect_inset(r, ui_metrics.gap / 2, 0);
    }
    ui_target(r, id);
    if (UI_TOUCH)
        ui_fill_round(r, ui_metrics.radius, ui_colors.surface);
    ui_row_background(r, id);
    draw_name_and_score(rect_inset(r, ui_metrics.gap, 0), player);
}

static void draw_bottom(struct rect r)
{
    char labels[QUICK_AMOUNTS][4], round[24];
    const char *list[QUICK_AMOUNTS];

    write_round(round, sizeof(round), state.game.table.round + 1);
    if (!UI_TOUCH) {
        ui_button(r, round, UI_SECONDARY, ID_ROUND);
        return;
    }
    for (int i = 0; i < QUICK_AMOUNTS; i++) {
        rb->snprintf(labels[i], sizeof(labels[i]), "%d", quick_amounts[i]);
        list[i] = labels[i];
    }
    ui_segments(rect_cut_left(&r, r.w * 58 / 100), list, QUICK_AMOUNTS,
                state.quick_amount, ID_AMOUNTS);
    rect_cut_left(&r, ui_metrics.gap);
    ui_button(r, round, UI_SECONDARY, ID_ROUND);
}

static void draw_hint(struct rect *area)
{
    char add[8];

    if (ui_focus() == ID_ROUND) {
        ui_key_hint(area, ui_tr(TABLETOP_NEXT_ROUND), NULL);
        return;
    }
    rb->snprintf(add, sizeof(add), "+%d", quick_amounts[state.quick_amount]);
    ui_key_hint(area, ui_tr(TABLETOP_POINTS), add);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    int players = state.game.rules.players;
    int gap = UI_SMALL ? 0 : ui_metrics.gap / 2;
    char title[32];

    write_title(title, sizeof(title));
    ui_header_action(&area, title, true, UI_ICON_UNDO, ID_UNDO);
    draw_hint(&area);
    draw_bottom(ui_cut_button_row(&area));
    /* a few players don't need all of it */
    area.h = MIN(area.h, players * LCD_HEIGHT * 3 / 10);
    for (int i = 0; i < players; i++)
        draw_player(rect_row(area, i, players, gap), i);
}

static void enter(void)
{
    state.last_screen = LAST_GAME;
}

/* ---- points ---- */

static void add(int player, int amount)
{
    bool was_won = game_winners(&state.game);
    char text[NAME_SIZE + 24], name[NAME_SIZE];
    unsigned winners;

    if (!game_add(&state.game, player, amount)) {
        ui_toast(ui_tr(TABLETOP_TOO_MUCH));
        return;
    }
    ui_log("add %d to %d", amount, player);
    winners = game_winners(&state.game);
    if (!was_won && winners == 1u << player) {
        rb->snprintf(text, sizeof(text), ui_tr(TABLETOP_WINS),
                     player_name(name, &state.game_names, player));
        ui_toast(text);
    }
    state_changed();
}

static void add_typed(int amount)
{
    if (amount)
        add(asked_player, amount);
}

static void take_typed(int amount)
{
    add_typed(-amount);
}

static void ask_points(int player)
{
    struct number_question question = {
        .player = player, .detail = TABLETOP_NOW,
        .detail_value = state.game.table.scores[player], .most = MAX_AMOUNT,
        .actions = { { TABLETOP_TAKE, TABLETOP_TAKE_NUMBER, take_typed },
                     { TABLETOP_ADD, TABLETOP_ADD_NUMBER, add_typed } },
        .action_count = 2,
    };

    asked_player = player;
    number_open(&question);
}

/* ---- events ---- */

static void undo(void)
{
    if (game_undo(&state.game))
        ui_say("OK");
    else
        ui_toast(ui_tr(TABLETOP_NOTHING_TO_UNDO));
}

static void next_round(void)
{
    game_next_round(&state.game);
}

static void change_names(void)
{
    names_open(&state.game_names, &state.game.rules.players, true);
}

static void choose_amount(void)
{
    static const char *const amounts[QUICK_AMOUNTS] = {
        "+1", "+2", "+5", "+10",
    };
    int chosen = ui_choose(ui_tr(TABLETOP_RIGHT_ADDS), amounts, QUICK_AMOUNTS,
                           state.quick_amount);

    if (chosen >= 0)
        state.quick_amount = chosen;
}

static void start_new_game(void)
{
    if (!ui_confirm(ui_tr(TABLETOP_END_GAME)))
        return;
    state.game_is_on = 0;
    ui_pop();
    game_setup_open();
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(TABLETOP_UNDO), ui_tr(TABLETOP_HISTORY), ui_tr(TABLETOP_NAMES),
        ui_tr(TABLETOP_NEW_GAME), ui_tr(TABLETOP_WHAT_RIGHT_ADDS),
    };
    static void (*const actions[])(void) = {
        undo, game_steps_open, change_names, start_new_game, choose_amount,
    };
    int count = ARRAYLEN(entries) - (UI_TOUCH ? 1 : 0);
    int chosen = score_menu(ui_tr(TABLETOP_GAME), entries, count);

    if (chosen >= 0)
        actions[chosen]();
}

static void activate(int target)
{
    int amount = quick_amounts[state.quick_amount];

    if (target == ID_UNDO)
        undo();
    else if (target == ID_ROUND)
        next_round();
    else if (target >= ID_AMOUNTS)
        state.quick_amount = target - ID_AMOUNTS;
    else if (target >= ID_MORE)
        add(target - ID_MORE, amount);
    else if (target >= ID_LESS)
        add(target - ID_LESS, -amount);
    else
        ask_points(target - ID_PLAYERS);
}

/* Right adds to the player with the focus */
static bool right_key(const struct ui_event *event)
{
    int player = ui_focus() - ID_PLAYERS;

    if (UI_TOUCH || player < 0 || player >= state.game.rules.players)
        return false;
    if (event->repeat == 0)
        add(player, quick_amounts[state.quick_amount]);
    return true;
}

static bool event(const struct ui_event *event)
{
    if (event->type == ui_onward_key())  /* Right, from the right: Left */
        return right_key(event);
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        break;
    case UI_KEY_MENU:
        open_menu();
        break;
    default:
        return false;
    }
    state_changed();
    return true;
}

void game_play_open(void)
{
    static const struct ui_screen game_screen = {
        .name = "game", .enter = enter, .draw = draw, .event = event,
        .keep_awake = true,
    };

    ui_push(&game_screen);
    ui_set_focus(ID_PLAYERS);
}
