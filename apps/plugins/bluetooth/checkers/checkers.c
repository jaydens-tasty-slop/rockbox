/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Checkers between two players, two on one player, or against the computer */
#define TEXTS_FOR_btcheckers
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "../multiplayer/mp_board.h"
#include "checkers_model.h"
#include "plugintexts/bluetooth_english.h"

#define TICK_HZ         10
#define THINK_FOR       (10 * HZ)   /* at most */
#define THINK_AFTER_MS  400     /* the move just made shows first */

/* The first byte of a message */
enum { MESSAGE_MOVE = 1, MESSAGE_RESIGN };

enum { ID_BOARD = 1 };

struct level { int depth; long budget; };
static const struct level levels[] = { { 2, 3000 }, { 4, 30000 },
                                       { 8, 150000 } };

static struct checkers game;
static struct checkers_move legal[CHECKERS_MOVES_MAX];
static int legal_count;

static int my_side;             /* with a second player or the computer */
static int picked = -1;         /* where the move being made starts */
static uint8_t path[CHECKERS_PATH_MAX];
static int path_length;         /* its landings so far */
static struct checkers_move last;
static bool has_last;

static struct checkers shown;   /* the board with the move being made */
static long think_at, think_until;

static void draw_piece(struct rect r, int place);
static int place_marks(int place);

static struct mp_board board = {
    .style = MP_BOARD_SQUARES, .columns = CHECKERS_SIDE,
    .rows = CHECKERS_SIDE, .id = ID_BOARD, .draw_piece = draw_piece,
    .marks = place_marks,
};

static long now_ms(void)
{
    return *rb->current_tick * (1000 / HZ);
}

/* Whose move the keys and taps make */
static bool may_move(void)
{
    if (mp_is_over())
        return false;
    if (mp_against_computer() || !mp_is_local())
        return game.to_move == my_side;
    return true;
}

static int square_of(int place)
{
    return checkers_square_at(place % CHECKERS_SIDE, place / CHECKERS_SIDE);
}

static int place_of(int square)
{
    int column, row;

    checkers_place(square, &column, &row);
    return column + row * CHECKERS_SIDE;
}

/* ---- Messages ---- */

static void send_move(const struct checkers_move *move)
{
    uint8_t data[3 + CHECKERS_PATH_MAX] = { MESSAGE_MOVE, move->from,
                                            move->length };

    rb->memcpy(data + 3, move->to, move->length);
    mp_send(data, 3 + move->length);
}

/* ---- The game ---- */

/* `winner` is a side, or -1 for a draw; `name` goes in the text `why` */
static void finish_with(int winner, int why, const char *name)
{
    int words;

    if (winner < 0)
        words = BT_DRAW;
    else if (mp_is_local() && !mp_against_computer())
        words = winner == 0 ? BT_CHECKERS_DARK_WON : BT_CHECKERS_LIGHT_WON;
    else if (winner == my_side)
        words = BT_YOU_WON;
    else
        words = mp_against_computer() ? BT_COMPUTER_WON : BT_YOU_LOST;
    mp_show_result_soon(words, why, name, NULL);
}

static void check_end(void)
{
    switch (checkers_end(&game))
    {
    case CHECKERS_PLAYING:
        return;
    case CHECKERS_DRAW:
        finish_with(-1, BT_CHECKERS_40, NULL);
        return;
    case CHECKERS_FIRST_WON:
    case CHECKERS_SECOND_WON:
        finish_with(game.to_move ^ 1, game.to_move ? BT_CHECKERS_LIGHT_STUCK
                                                   : BT_CHECKERS_DARK_STUCK,
                    NULL);
        return;
    }
}

/* "Black, C3, D4". Before it is played. */
static void say_move(const struct checkers_move *move)
{
    char from[8], to[8], text[32];

    if (!ui_speaks())
        return;
    mp_board_place_name(&board, place_of(move->from), from);
    mp_board_place_name(&board, place_of(move->to[move->length - 1]), to);
    rb->snprintf(text, sizeof(text), "%s, %s, %s",
                 game.to_move ? "White" : "Black", from, to);
    ui_say(text);
}

static void play(const struct checkers_move *move)
{
    say_move(move);
    ui_log("checkers: move %d-%d by %d", move->from, move->to[move->length - 1],
           game.to_move);
    checkers_play(&game, move);
    last = *move;
    has_last = true;
    picked = -1;
    path_length = 0;
    legal_count = checkers_moves(&game, legal);
    check_end();
    if (!mp_is_over() && mp_against_computer() && game.to_move != my_side)
        think_at = now_ms() + THINK_AFTER_MS;
    ui_redraw();
}

static void resign(int side)
{
    static const uint8_t message = MESSAGE_RESIGN;
    bool two_here = mp_is_local() && !mp_against_computer();

    mp_send(&message, 1);               /* in a local match it sends nothing */
    finish_with(side ^ 1, !two_here ? BT_YOU_RESIGNED
                          : side ? BT_CHECKERS_LIGHT_RESIGNED
                                 : BT_CHECKERS_DARK_RESIGNED, NULL);
}

/* A piece of the side at the bottom of the screen that can move first */
static int first_movable(bool second_side)
{
    struct checkers start = game;
    static struct checkers_move moves[CHECKERS_MOVES_MAX];

    start.to_move = second_side ? 1 : 0;
    checkers_moves(&start, moves);
    return moves[0].from;
}

static void begin(void)
{
    checkers_start(&game);
    legal_count = checkers_moves(&game, legal);
    my_side = mp_moves_first() ? 0 : 1;
    ui_log("checkers: my side %d", my_side);
    picked = -1;
    path_length = 0;
    has_last = false;
    board.turned = my_side == 1 && !(mp_is_local() && !mp_against_computer());
    mp_board_set_cursor(&board, place_of(first_movable(board.turned)));
    if (mp_against_computer() && my_side == 1)
        think_at = now_ms() + THINK_AFTER_MS;
}

static void take_message(const uint8_t *data, int size)
{
    struct checkers_move move;

    if (mp_is_over() || size < 1)
        return;
    if (data[0] == MESSAGE_RESIGN && size == 1)
    {
        finish_with(my_side, BT_THEY_RESIGNED, mp_other_name());
        ui_redraw();
        return;
    }
    if (data[0] != MESSAGE_MOVE || size < 4 || data[2] > CHECKERS_PATH_MAX
        || size != 3 + data[2] || game.to_move == my_side)
        return;
    move.from = data[1];
    move.length = data[2];
    rb->memcpy(move.to, data + 3, move.length);
    if (checkers_is_legal(&game, &move))
        play(&move);
    else
        ui_log("checkers: their move from %d is not legal", move.from);
}

/* ---- Choosing a move ---- */

/* A legal move that goes on from what is chosen so far to `square`, or that
 * the landings so far complete (square -1) */
static const struct checkers_move *move_through(int square)
{
    for (int i = 0; i < legal_count; i++)
    {
        const struct checkers_move *move = &legal[i];

        if (move->from != picked || move->length < path_length
            || rb->memcmp(move->to, path, path_length) != 0)
            continue;
        if (square < 0 ? move->length == path_length
                       : move->length > path_length
                         && move->to[path_length] == square)
            return move;
    }
    return NULL;
}

static bool starts_a_move(int square)
{
    for (int i = 0; i < legal_count; i++)
        if (legal[i].from == square)
            return true;
    return false;
}

static bool must_take(void)
{
    int rows;

    if (legal_count == 0)
        return false;
    rows = legal[0].from / 4 - legal[0].to[0] / 4;
    return rows == 2 || rows == -2;
}

static void choose(int place)
{
    int square = square_of(place);
    uint8_t piece = square >= 0 ? game.square[square] : 0;

    if (!may_move() || square < 0)
        return;
    if (path_length == 0 && starts_a_move(square))
        picked = picked == square ? -1 : square;
    else if (picked >= 0 && move_through(square))
    {
        const struct checkers_move *done;

        path[path_length++] = square;
        done = move_through(-1);
        if (done)
        {
            send_move(done);
            play(done);
            return;
        }
    }
    else if (path_length > 0 && square == path[path_length - 1])
    {
        picked = -1;            /* the piece where it is now: start again */
        path_length = 0;
    }
    else if (path_length == 0 && piece
             && checkers_side_of(piece) == game.to_move)
        ui_toast(ui_tr(must_take() ? BT_CHECKERS_MUST_TAKE : BT_CANT_MOVE));
    ui_redraw();
}

/* ---- Drawing ---- */

static void update_shown(void)
{
    shown = game;
    if (picked >= 0 && path_length > 0)
    {
        struct checkers_move part = { .from = picked, .length = path_length };

        rb->memcpy(part.to, path, path_length);
        checkers_play(&shown, &part);
    }
}

static int place_marks(int place)
{
    int square = square_of(place), marks = 0;
    int at = path_length > 0 ? path[path_length - 1] : picked;

    if (square < 0)
        return 0;
    if (picked >= 0 && square == at)
        marks |= MP_MARK_PICKED;
    if (picked >= 0 && move_through(square))
        marks |= MP_MARK_TARGET;
    if (has_last && square == last.from)
        marks |= MP_MARK_LAST;
    for (int i = 0; has_last && i < last.length; i++)
        if (square == last.to[i])
            marks |= MP_MARK_LAST;
    return marks;
}

static void draw_disc(int x, int y, int radius, int side)
{
    ui_color fill = side == 0 ? mp_board_dark_piece() : mp_board_light_piece();
    ui_color edge = ui_mix(fill, side == 0 ? 0xFFFFFF : 0x000000, 40);

    ui_circle(x, y, radius, edge);
    ui_circle(x, y, radius - 1, fill);
    if (radius >= 6)
        ui_ring(x, y, radius * 3 / 5, 1, edge);
}

static void draw_piece(struct rect r, int place)
{
    int square = square_of(place), radius = r.w * 2 / 5;
    int lift = MAX(1, r.h / 10);
    uint8_t piece;

    if (square < 0)
        return;
    piece = shown.square[square];
    if (!piece)
        return;
    if (piece & CHECKERS_KING)  /* a king is two men, one on the other */
    {
        draw_disc(rect_mid_x(r), rect_mid_y(r) + lift, radius,
                  checkers_side_of(piece));
        draw_disc(rect_mid_x(r), rect_mid_y(r) - lift, radius,
                  checkers_side_of(piece));
    }
    else
        draw_disc(rect_mid_x(r), rect_mid_y(r), radius, checkers_side_of(piece));
}

/* For speech: what is there, or "". Light and dark have no clip. */
static void describe(int place, char *text, size_t size)
{
    int square = square_of(place);
    int piece = square < 0 ? 0 : shown.square[square];

    if (piece)
        rb->snprintf(text, size, "%s%s",
                     checkers_side_of(piece) ? "White" : "Black",
                     piece & CHECKERS_KING ? ", King" : "");
}

static void status_text(char *text, int size)
{
    bool take = must_take();
    int text_id;

    if (mp_is_over())
        rb->strlcpy(text, mp_headline(), size);
    else if (mp_against_computer() && game.to_move != my_side)
        rb->strlcpy(text, ui_tr(BT_THINKING), size);
    else if (!mp_is_local() && game.to_move != my_side)
        rb->snprintf(text, size, ui_tr(BT_THEIR_MOVE), mp_other_name());
    else
    {
        if (mp_is_local() && !mp_against_computer())
            text_id = game.to_move
                ? take ? BT_CHECKERS_LIGHT_TAKES : BT_CHECKERS_LIGHT_TO_MOVE
                : take ? BT_CHECKERS_DARK_TAKES : BT_CHECKERS_DARK_TO_MOVE;
        else if (take)
            text_id = BT_CHECKERS_TAKE;
        else if (mp_is_local())
            text_id = BT_YOUR_MOVE;
        else
            text_id = my_side ? BT_CHECKERS_YOU_LIGHT : BT_CHECKERS_YOU_DARK;
        rb->strlcpy(text, ui_tr(text_id), size);
    }
}

static void say_cursor(void)
{
    char piece[32] = "";

    describe(board.cursor, piece, sizeof(piece));
    mp_board_say_cursor(&board, piece);
}

static void play_draw(void)
{
    struct rect area = ui_screen_area();
    char text[96];

    if (UI_TOUCH)
        ui_header(&area, ui_tr(BT_CHECKERS), true);
    status_text(text, sizeof(text));
    ui_text(rect_cut_top(&area, ui_metrics.text), text,
            may_move() ? ui_colors.text : ui_colors.text_dim, UI_CENTER);
    rect_cut_top(&area, ui_metrics.gap / 2);
    update_shown();
    mp_board_draw(&board, area);
    if (ui_is_read())
        say_cursor();
}

/* ---- Events ---- */

static void game_menu(void)
{
    const char *const entries[] = { ui_tr(BT_RESIGN), ui_tr(BT_LEAVE_GAME) };
    int choice;

    if (!mp_is_local())
        mp_away();              /* the menu stops the polling */
    choice = mp_is_over() ? 1 : ui_choose(ui_tr(BT_CHECKERS), entries, 2, -1);

    if (choice == 0 && ui_confirm(ui_tr(BT_ASK_RESIGN)))
        resign(mp_is_local() && !mp_against_computer() ? game.to_move
                                                       : my_side);
    else if (choice == 1)
        mp_ask_to_leave();
    ui_redraw();
}

static bool play_event(const struct ui_event *event)
{
    int chosen;

    if (event->type == UI_KEY_MENU || event->type == UI_KEY_SELECT_LONG
        || event->type == UI_KEY_BACK)
    {
        game_menu();
        return true;
    }
    if (!mp_board_event(&board, event, &chosen))
        return false;
    if (chosen >= 0)
        choose(chosen);
    return true;
}

/* Asked while the computer thinks. Others run meanwhile, or the music stops
 * and the watchdog bites. A key has it move, and is then taken as ever; so
 * does the end of its time */
static bool should_hurry(void)
{
    rb->yield();
    return ui_interrupted() || TIME_AFTER(*rb->current_tick, think_until);
}

static void play_tick(void)
{
    if (!mp_is_over() && mp_against_computer() && game.to_move != my_side
        && think_at && TIME_AFTER(now_ms(), think_at) && !ui_interrupted())
    {
        const struct level *level = &levels[mp_chosen(0)];
        struct checkers_move move;

        think_at = 0;
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(true);
#endif
        think_until = *rb->current_tick + THINK_FOR;
        move = checkers_think(&game, level->depth, level->budget,
            mp_seed() ^ (uint32_t)*rb->current_tick, should_hurry);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(false);
#endif
        play(&move);
    }
}

static void play_enter(void)
{
    ui_set_focus(ID_BOARD);
}

static const struct ui_screen play_screen = {
    .name = "checkers", .enter = play_enter, .draw = play_draw,
    .event = play_event, .tick = play_tick, .tick_hz = TICK_HZ, .grid = true,
    .keep_awake = true,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const ui_text_id level_names[] = { BT_EASY, BT_MEDIUM, BT_HARD };
    static const struct mp_game_option options[] = {
        { .label = BT_LEVEL, .choices = level_names,
          .count = ARRAYLEN(level_names), .initial = 1, .computer_only = true },
    };
    static const struct mp_game game_info = {
        .id = "checkers", .version = 1, .texts = &bluetooth_texts,
        .title = BT_CHECKERS, .help = BT_CHECKERS_HELP,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &play_screen, .start = begin, .message = take_message,
        .local_label = BT_TWO_HERE,
        .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game_info);
}
