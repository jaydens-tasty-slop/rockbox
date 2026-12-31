/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reversi on touch players: a tap on a marked square places the disc. The
 * rules and the computer's players are the common ones. */
#include "plugin.h"
#include "reversi-game.h"
#include "reversi-strategy.h"
#include "../bluetooth/multiplayer/mp_board.h"
#include "lib/ui/ui.h"
#include "plugintexts/reversi.h"
#include "plugintexts/reversi_english.h"

#define TICK_HZ     10
#define THINK_TICKS (HZ * 6 / 10)       /* the move just made shows first */
#define FELT        0x2E7A55

enum { ID_BOARD = 1, ID_NEW_GAME };

/* Who plays a side */
static const struct { ui_text_id name; const game_strategy_t *strategy; }
players[] = {
    { REVERSI_YOU, &strategy_human },
    { REVERSI_EASY_ROBOT, &strategy_naive },
    { REVERSI_ROBOT, &strategy_simple },
};
enum { YOU, EASY, ROBOT };

static reversi_board_t game;
static int to_move;                     /* BLACK or WHITE */
static int black_player = YOU, white_player = ROBOT;
static bool is_over;
static int last_place;                  /* -1: none yet */
static long think_at;

static void draw_place(struct rect r, int place);
static int place_marks(int place);

static struct mp_board board = {
    .style = MP_BOARD_PLAIN, .columns = BOARD_SIZE, .rows = BOARD_SIZE,
    .id = ID_BOARD, .draw_piece = draw_place, .marks = place_marks,
};

/* A place counts from the bottom row, the game's rows from the top */
static int row_of(int place)
{
    return BOARD_SIZE - 1 - place / BOARD_SIZE;
}

static int column_of(int place)
{
    return place % BOARD_SIZE;
}

static const char *side_name(int side)
{
    return ui_tr(side == BLACK ? REVERSI_BLACK : REVERSI_WHITE);
}

static int player_of(int side)
{
    return side == BLACK ? black_player : white_player;
}

static bool is_computers_turn(void)
{
    return !is_over && player_of(to_move) != YOU;
}

/* ---- The game ---- */

static void next_turn(void)
{
    int passes = reversi_count_passes(&game, to_move);

    if (passes == 2)
        is_over = true;
    else if (passes == 1) {
        ui_toast(ui_tr(to_move == BLACK ? REVERSI_BLACK_PASSES
                                        : REVERSI_WHITE_PASSES));
        to_move = reversi_flipped_color(to_move);
    }
    think_at = *rb->current_tick + THINK_TICKS;
    ui_redraw();
}

static void new_game(void)
{
    reversi_init_game(&game);
    to_move = BLACK;
    is_over = false;
    last_place = -1;
    next_turn();
}

static void place_disc(int row, int column)
{
    if (reversi_make_move(&game, row, column, to_move) == 0) {
        ui_toast(ui_tr(REVERSI_NOT_THERE));
        return;
    }
    last_place = column + (BOARD_SIZE - 1 - row) * BOARD_SIZE;
    to_move = reversi_flipped_color(to_move);
    next_turn();
}

static void computer_moves(void)
{
    move_t move;

    if (!is_computers_turn() || TIME_BEFORE(*rb->current_tick, think_at))
        return;
    ui_boost_cpu(true);
    move = players[player_of(to_move)].strategy->move_func(&game, to_move);
    ui_boost_cpu(false);
    place_disc(MOVE_ROW(move), MOVE_COL(move));
}

/* ---- Drawing ---- */

static void draw_disc(int x, int y, int radius, int side)
{
    ui_color fill = side == BLACK ? mp_board_dark_piece()
                                  : mp_board_light_piece();

    ui_circle(x, y, radius, ui_mix(fill, side == BLACK ? 0xFFFFFF : 0x000000,
                                   40));
    ui_circle(x, y, radius - 1, fill);
}

static void draw_place(struct rect r, int place)
{
    int piece = game.board[row_of(place)][column_of(place)];

    ui_fill(rect_inset(r, 1, 1), FELT);
    if (piece == FREE)
        return;
    draw_disc(rect_mid_x(r), rect_mid_y(r), r.w * 2 / 5, piece);
    if (place == last_place)
        ui_circle(rect_mid_x(r), rect_mid_y(r), MAX(r.w / 10, 2),
                  ui_colors.accent);
}

static int place_marks(int place)
{
    bool can_move = !is_over && !is_computers_turn() &&
                    reversi_is_valid_move(&game, row_of(place),
                                          column_of(place), to_move);

    return can_move ? MP_MARK_TARGET : 0;
}

/* A side's disc and its count; the one to move has a frame */
static void draw_side(struct rect r, int side, int count)
{
    char text[8];
    int radius = r.h / 3;
    struct rect disc;

    ui_fill_round(r, ui_metrics.radius, ui_colors.surface);
    if (!is_over && side == to_move)
        ui_outline_round(r, ui_metrics.radius, 2, ui_colors.accent);
    rect_cut_left(&r, ui_metrics.gap);
    disc = rect_cut_left(&r, 2 * radius);
    draw_disc(rect_mid_x(disc), rect_mid_y(disc), radius, side);
    rect_cut_left(&r, ui_metrics.gap);
    rb->snprintf(text, sizeof(text), "%d", count);
    rect_cut_right(&r, ui_metrics.gap);
    ui_text(rect_cut_right(&r, ui_text_width("00")), text, ui_colors.text,
            UI_RIGHT);
    ui_text(r, ui_tr(player_of(side) == YOU ? REVERSI_YOU : REVERSI_ROBOT),
            ui_colors.text_dim, UI_LEFT);
}

static int status_text(int white, int black)
{
    bool blacks = to_move == BLACK;

    if (is_over)
        return white == black ? REVERSI_DRAW
             : white > black ? REVERSI_WHITE_WON : REVERSI_BLACK_WON;
    if (is_computers_turn())
        return blacks ? REVERSI_BLACK_THINKS : REVERSI_WHITE_THINKS;
    return blacks ? REVERSI_BLACK_TAP : REVERSI_WHITE_TAP;
}

static void say_cursor(void)
{
    int piece = game.board[row_of(board.cursor)][column_of(board.cursor)];

    mp_board_say_cursor(&board, piece == FREE ? "" : side_name(piece));
}

static void reversi_draw(void)
{
    struct rect area = ui_screen_area();
    struct rect sides, status;
    int white, black;

    reversi_count_occupied_cells(&game, &white, &black);
    ui_header(&area, ui_tr(REVERSI_NAME), true);
    sides = rect_cut_top(&area, ui_metrics.text * 3 / 2);
    draw_side(rect_column(sides, 0, 2, ui_metrics.gap), BLACK, black);
    draw_side(rect_column(sides, 1, 2, ui_metrics.gap), WHITE, white);
    status = rect_cut_bottom(&area, is_over ? ui_metrics.button
                                            : ui_metrics.text);
    if (is_over)
        ui_button(rect_cut_right(&status, status.w / 2),
                  ui_tr(REVERSI_NEW_GAME), UI_PRIMARY, ID_NEW_GAME);
    ui_text(status, ui_tr(status_text(white, black)), ui_colors.text,
            is_over ? UI_LEFT : UI_CENTER);
    mp_board_draw(&board, rect_inset(area, 0, ui_metrics.gap / 2));
    if (ui_is_read())
        say_cursor();
}

/* ---- The menu ---- */

static void choose_player(int side)
{
    const char *names[ARRAYLEN(players)];
    int *player = side == BLACK ? &black_player : &white_player;
    int choice;

    for (int i = 0; i < (int)ARRAYLEN(players); i++)
        names[i] = ui_tr(players[i].name);
    choice = ui_choose(side_name(side), names, ARRAYLEN(names), *player);
    if (choice >= 0)
        *player = choice;
    think_at = *rb->current_tick + THINK_TICKS;
}

static void reversi_menu(void)
{
    enum { NEW_GAME, BLACK_PLAYER, WHITE_PLAYER };
    const char *const entries[] = {
        ui_tr(REVERSI_NEW_GAME), ui_tr(REVERSI_WHO_BLACK),
        ui_tr(REVERSI_WHO_WHITE),
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(REVERSI_NAME), .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(REVERSI_HELP), .about = ui_tr(REVERSI_ABOUT),
    };

    switch (ui_app_menu(&menu)) {
    case NEW_GAME:
        new_game();
        break;
    case BLACK_PLAYER:
        choose_player(BLACK);
        break;
    case WHITE_PLAYER:
        choose_player(WHITE);
        break;
    }
    ui_redraw();
}

/* ---- */

static bool reversi_event(const struct ui_event *event)
{
    int chosen;

    if (event->type == UI_KEY_MENU) {
        reversi_menu();
        return true;
    }
    if (event->type == UI_ACTIVATE && event->target == ID_NEW_GAME) {
        new_game();
        return true;
    }
    if (!mp_board_event(&board, event, &chosen))
        return false;
    if (chosen >= 0 && !is_over && !is_computers_turn())
        place_disc(row_of(chosen), column_of(chosen));
    return true;
}

static void reversi_enter(void)
{
    static const ui_color colors[] = { FELT };

    ui_use_colors(colors, ARRAYLEN(colors));
    ui_set_focus(ID_BOARD);
}

static const struct ui_screen reversi_screen = {
    .name = "reversi", .enter = reversi_enter, .draw = reversi_draw,
    .event = reversi_event, .tick = computer_moves, .tick_hz = TICK_HZ,
    .grid = true, .keep_awake = true,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "reversi", .first = &reversi_screen, .texts = &reversi_texts,
    };

    (void)parameter;
    rb->srand(*rb->current_tick);
    new_game();
    return ui_run(&app);
}
