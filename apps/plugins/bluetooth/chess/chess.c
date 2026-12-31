/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Chess between two players, two on one player, or against GNU Chess */
#define TEXTS_FOR_chessbox
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "../multiplayer/mp_board.h"
#include "chess_model.h"
#include "chess_pieces.h"
#include "chess_save.h"
#include "computer.h"
#include "plugintexts/bluetooth_english.h"
#include "lib/np_sheet_none.h"

#define TICK_HZ         10
#define THINK_AFTER_MS  400     /* the move just made shows first */

/* The first byte of a message. A draw is offered while the other one is to
 * move, and accepted by them instead of a move: the two never cross. */
enum { MESSAGE_MOVE = 1, MESSAGE_RESIGN, MESSAGE_DRAW_OFFER,
       MESSAGE_DRAW_ACCEPT };
#define MOVE_BYTES      3       /* MESSAGE_MOVE and the move, low byte first */

enum { ID_BOARD = 1 };

/* Where the cursor starts: e2, e7 */
enum { KINGS_PAWN_WHITE = 12, KINGS_PAWN_BLACK = 52 };

/* In place of the side that won: a draw, or not over */
enum { NOBODY = -1, STILL_OPEN = -2 };

#define GAME_MOVES_MAX  600     /* half-moves listed, for saving the game */

/* Kept on the card when a local match is left (the lobby's Continue) */
static struct
{
    struct chess game;
    uint16_t moves;             /* half-moves played */
    int8_t my_side;             /* 0 White; with someone or the computer */
    chess_move list[GAME_MOVES_MAX];    /* the first of them */
} match;
static chess_move legal[CHESS_MOVES_MAX];
static int legal_count;

static int picked = -1;
static chess_move last;
static bool has_last;

/* "We" are the player here: both, when two play on one player. A move brings
 * the next phase, also in place of an answer to a draw offered. */
static enum phase
{
    OUR_MOVE,
    OUR_MOVE_OR_DRAW,           /* they have offered a draw */
    THEIR_MOVE,
    THEIR_MOVE_OR_DRAW,         /* we have */
    COMPUTERS_MOVE,             /* it starts to think at think_at */
} phase;
static long think_at;

static int result;              /* the winner, as chess_save_pgn() takes it */
static bool saved;              /* as it stands */
static bool hurried;            /* a key while the computer thinks */

static void draw_piece(struct rect r, int place);
static int square_marks(int place);
static void describe(int place, char *text, size_t size);

static struct mp_board board = {
    .style = MP_BOARD_SQUARES, .columns = 8, .rows = 8, .id = ID_BOARD,
    .draw_piece = draw_piece, .marks = square_marks,
};

static long now_ms(void)
{
    return *rb->current_tick * (1000 / HZ);
}

static const char *side_name(int side)
{
    return side == 0 ? "White" : "Black";
}

static bool two_here(void)
{
    return mp_is_local() && !mp_against_computer();
}

static bool may_move(void)
{
    return !mp_is_over() && (phase == OUR_MOVE || phase == OUR_MOVE_OR_DRAW);
}

/* ---- Messages ---- */

/* In a local match mp_send() sends nothing */
static void send(uint8_t message)
{
    mp_send(&message, 1);
}

static void send_move(chess_move move)
{
    uint8_t data[MOVE_BYTES] = { MESSAGE_MOVE, move & 0xFF, move >> 8 };

    mp_send(data, sizeof(data));
}

/* ---- The end ---- */

/* `winner` is a side or NOBODY; `name` goes in the text `why` */
static void finish(int winner, int why, const char *name)
{
    int headline;

    if (winner == NOBODY)
        headline = BT_CHESS_DRAW;
    else if (two_here())
        headline = winner == 0 ? BT_WHITE_WON : BT_BLACK_WON;
    else if (winner == match.my_side)
        headline = BT_YOU_WON;
    else
        headline = mp_against_computer() ? BT_COMPUTER_WON : BT_YOU_LOST;
    result = winner;
    saved = false;
    mp_show_result_soon(headline, why, name, NULL);
}

static void check_end(void)
{
    static const ui_text_id draws[] = {
        [CHESS_STALEMATE] = BT_CHESS_STALEMATE,
        [CHESS_FIFTY_MOVES] = BT_CHESS_50,
        [CHESS_REPETITION] = BT_CHESS_REPEATED,
        [CHESS_NO_MATERIAL] = BT_CHESS_NO_MATERIAL,
    };
    enum chess_end end = chess_end(&match.game);

    if (end == CHESS_CHECKMATE)
        finish(match.game.now.to_move ^ 1, BT_CHESS_CHECKMATE, NULL);
    else if (end != CHESS_PLAYING)
        finish(NOBODY, draws[end], NULL);
}

/* ---- Saving ---- */

static bool can_save(void)
{
    return match.moves > 0 && match.moves <= GAME_MOVES_MAX && !saved;
}

/* Behind the others in the file that Chess Games shows */
static void save_game(void)
{
    const char *white, *black;

    mp_record_names(match.my_side == 0, "White", "Black", &white, &black);
    saved = mp_tell_recorded(chess_save_pgn(match.list, match.moves, white,
                                            black, result),
                             BT_CHESS_SAVED);
}

/* ---- Playing ---- */

/* A longer game is played on, but can't be saved */
static void note_move(chess_move move)
{
    if (match.moves < GAME_MOVES_MAX)
        match.list[match.moves] = move;
    match.moves++;
    saved = false;
}

static void computer_lost_track(void)
{
    finish(NOBODY, BT_CHESS_LOST_TRACK, NULL);
    result = STILL_OPEN;
}

/* "White, Pawn, E2, E4": what the board shows by two marks. Before the move
 * is played. */
static void say_move(chess_move move)
{
    char piece[24], from[8], to[8], text[48];

    if (!ui_speaks())
        return;
    describe(CHESS_FROM(move), piece, sizeof(piece));
    mp_board_place_name(&board, CHESS_FROM(move), from);
    mp_board_place_name(&board, CHESS_TO(move), to);
    rb->snprintf(text, sizeof(text), "%s, %s, %s", piece, from, to);
    ui_say(text);
}

/* After every change of the board or the sides */
static void begin_turn(void)
{
    if (two_here() || match.game.now.to_move == match.my_side)
        phase = OUR_MOVE;
    else if (!mp_against_computer())
        phase = THEIR_MOVE;
    else
    {
        phase = COMPUTERS_MOVE;
        think_at = now_ms() + THINK_AFTER_MS;
    }
}

/* A move of either side, on the board and for all that follows from it */
static void take_move(chess_move move)
{
    char text[6];

    chess_move_text(move, text);
    ui_log("chess: move %s by %d", text, match.game.now.to_move);
    say_move(move);
    chess_play(&match.game, move);
    note_move(move);
    last = move;
    has_last = true;
    picked = -1;
    legal_count = chess_moves(&match.game.now, legal);
    if (!mp_is_over())
        check_end();
    begin_turn();
    ui_redraw();
}

/* A move of one of the players: the computer makes it on its board too */
static void play(chess_move move)
{
    char text[6];

    chess_move_text(move, text);
    if (mp_against_computer()
        && !computer_follow(match.game.now.to_move, text))
        computer_lost_track();
    take_move(move);
}

/* Asked while the computer thinks: a key or tap has it play at once, and so
 * do USB and switching off, but not a battery level or a volume */
static bool should_hurry(void)
{
    if (!hurried)
        hurried = ui_interrupted();
    return hurried;
}

/* The key that hurried it does nothing more */
static void forget_the_hurry(void)
{
    long until = *rb->current_tick + HZ;

    while (rb->button_status() != BUTTON_NONE
           && TIME_BEFORE(*rb->current_tick, until))
        rb->sleep(HZ / 50);
    ui_forget_presses();
}

/* It has made the move on its own board already */
static void computer_plays(void)
{
    char text[6];
    chess_move move;

    hurried = false;
    computer_think(text, sizeof(text), should_hurry);
    if (hurried)
    {
        ui_log("chess: the computer was hurried");
        forget_the_hurry();
    }
    move = chess_move_from_text(&match.game.now, text);
    if (move == CHESS_NO_MOVE)
        computer_lost_track();
    else
        take_move(move);
}

/* A new game or a continued one, from `match` */
static void set_up(bool resumed)
{
    bool from_black = match.my_side == 1 && !two_here();
    bool started = true;

    ui_log("chess: my side %d, move %d", match.my_side, match.moves);
    legal_count = chess_moves(&match.game.now, legal);
    picked = -1;
    has_last = false;
    board.turned = from_black;
    mp_board_set_cursor(&board, from_black ? KINGS_PAWN_BLACK
                                           : KINGS_PAWN_WHITE);
    if (mp_against_computer())
        started = resumed ? computer_resume(match.my_side ^ 1, mp_chosen(0),
                                            &match.game.now)
                          : computer_start(match.my_side ^ 1, mp_chosen(0));
    result = STILL_OPEN;
    saved = false;
    if (!started)
    {
        finish(NOBODY, BT_CHESS_NO_MEMORY, NULL);
        result = STILL_OPEN;
    }
    begin_turn();
}

static void begin(void)
{
    chess_start(&match.game);
    match.moves = 0;
    match.my_side = mp_moves_first() ? 0 : 1;
    set_up(false);
}

/* Worth keeping once begun; the lobby asks only while it isn't over */
static bool save(void)
{
    return match.moves > 0;
}

/* From a file: a position that could be played, or nothing */
static bool restore(void)
{
    if ((match.my_side & ~1) || !chess_can_go_on(&match.game))
        return false;
    set_up(true);
    return true;
}

/* False: it makes no sense now */
static bool act_on_message(const uint8_t *data, int size)
{
    bool their_move = phase == THEIR_MOVE || phase == THEIR_MOVE_OR_DRAW;
    chess_move move;

    if (size < 1 || size != (data[0] == MESSAGE_MOVE ? MOVE_BYTES : 1))
        return false;
    switch (data[0])
    {
    case MESSAGE_MOVE:
        move = data[1] | data[2] << 8;
        if (!their_move || !chess_is_legal(&match.game.now, move))
            return false;
        play(move);
        return true;
    case MESSAGE_RESIGN:
        finish(match.my_side, BT_THEY_RESIGNED, mp_other_name());
        return true;
    case MESSAGE_DRAW_OFFER:
        if (their_move)
            return false;
        phase = OUR_MOVE_OR_DRAW;
        return true;
    case MESSAGE_DRAW_ACCEPT:
        if (phase != THEIR_MOVE_OR_DRAW)
            return false;
        finish(NOBODY, BT_CHESS_AGREED, NULL);
        return true;
    default:
        return false;
    }
}

static void take_message(const uint8_t *data, int size)
{
    if (mp_is_over())
        return;
    if (!act_on_message(data, size))
        ui_log("chess: message of %d bytes not taken", size);
    ui_redraw();
}

/* ---- Choosing ---- */

static bool moves_from(int square)
{
    for (int i = 0; i < legal_count; i++)
        if (CHESS_FROM(legal[i]) == square)
            return true;
    return false;
}

static bool goes_to(int square)
{
    for (int i = 0; i < legal_count; i++)
        if (CHESS_FROM(legal[i]) == picked && CHESS_TO(legal[i]) == square)
            return true;
    return false;
}

static int promotion_choice(void)
{
    const char *const names[] = { ui_tr(BT_CHESS_QUEEN), ui_tr(BT_CHESS_ROOK),
                                  ui_tr(BT_CHESS_BISHOP),
                                  ui_tr(BT_CHESS_KNIGHT) };
    static const uint8_t kinds[] = { CHESS_QUEEN, CHESS_ROOK, CHESS_BISHOP,
                                     CHESS_KNIGHT };
    int choice;

    if (mp_against_computer())  /* its engine knows queens only */
        return CHESS_QUEEN;
    if (!mp_is_local())
        mp_away();
    choice = ui_choose(ui_tr(BT_CHESS_PROMOTE), names, ARRAYLEN(names), 0);
    return choice < 0 ? CHESS_NONE : kinds[choice];
}

static void move_to(int square)
{
    int from = picked, kind = CHESS_NONE;
    chess_move move;

    if (chess_promotes(&match.game.now, from, square))
    {
        kind = promotion_choice();
        if (kind == CHESS_NONE)
            return;
    }
    move = CHESS_MOVE(from, square, kind);
    send_move(move);
    play(move);
}

static void choose(int square)
{
    uint8_t piece = match.game.now.square[square];
    bool mine = piece && CHESS_SIDE(piece) == match.game.now.to_move;

    if (!may_move()) {
        ui_say("No");
        return;
    }
    if (picked >= 0 && goes_to(square))
    {
        move_to(square);
        return;
    }
    if (mine && moves_from(square))
        picked = picked == square ? -1 : square;
    else if (mine)
        ui_toast(ui_tr(chess_in_check(&match.game.now) ? BT_CHESS_IN_CHECK
                                                       : BT_CANT_MOVE));
    else if (picked >= 0)
        picked = -1;
    else
        ui_say("No");
    ui_redraw();
}

/* ---- Drawing ---- */

static bool is_king_in_check(int place)
{
    uint8_t piece = match.game.now.square[place];

    return CHESS_KIND(piece) == CHESS_KING
           && CHESS_SIDE(piece) == match.game.now.to_move
           && chess_in_check(&match.game.now);
}

static int square_marks(int place)
{
    int marks = 0;

    if (place == picked)
        marks |= MP_MARK_PICKED;
    if (picked >= 0 && goes_to(place))
        marks |= MP_MARK_TARGET;
    if (has_last && (place == CHESS_FROM(last) || place == CHESS_TO(last)))
        marks |= MP_MARK_LAST;
    if (is_king_in_check(place))
        marks |= MP_MARK_ALERT;
    return marks;
}

static void draw_piece(struct rect r, int place)
{
    int inset = MAX(1, r.w / 12);

    chess_draw_piece(rect_inset(r, inset, inset), match.game.now.square[place]);
}

/* For speech: "White, Pawn", or "" for an empty square */
static void describe(int place, char *text, size_t size)
{
    static const char *const pieces[] = {
        "", "Pawn", "Knight", "Bishop", "Rook", "Queen", "King",
    };
    int piece = match.game.now.square[place];

    if (!piece)
        text[0] = '\0';
    else
        rb->snprintf(text, size, "%s, %s", side_name(CHESS_SIDE(piece)),
                     pieces[CHESS_KIND(piece)]);
}

static void status_text(char *text, int size)
{
    bool check = chess_in_check(&match.game.now);
    int whose;

    if (mp_is_over())
        rb->strlcpy(text, mp_headline(), size);
    else if (phase == OUR_MOVE_OR_DRAW)
        rb->snprintf(text, size, ui_tr(BT_CHESS_OFFERED), mp_other_name());
    else if (phase == COMPUTERS_MOVE)
        rb->strlcpy(text, ui_tr(BT_THINKING), size);
    else if (!two_here() && !may_move())
        rb->snprintf(text, size, ui_tr(BT_THEIR_MOVE), mp_other_name());
    else
    {
        if (!two_here())
            whose = check ? BT_CHESS_YOU_IN_CHECK : BT_YOUR_MOVE;
        else if (match.game.now.to_move == 0)
            whose = check ? BT_CHESS_WHITE_IN_CHECK : BT_WHITE_TO_MOVE;
        else
            whose = check ? BT_CHESS_BLACK_IN_CHECK : BT_BLACK_TO_MOVE;
        rb->strlcpy(text, ui_tr(whose), size);
    }
}

static void say_cursor(void)
{
    char piece[32];

    describe(board.cursor, piece, sizeof(piece));
    mp_board_say_cursor(&board, piece);
}

static void play_draw(void)
{
    struct rect area = ui_screen_area();
    char text[96];

    if (UI_TOUCH)
        ui_header(&area, ui_tr(BT_CHESS), true);
    status_text(text, sizeof(text));
    ui_text(rect_cut_top(&area, ui_metrics.text), text,
            may_move() ? ui_colors.text : ui_colors.text_dim, UI_CENTER);
    rect_cut_top(&area, ui_metrics.gap / 2);
    mp_board_draw(&board, area);
    if (ui_is_read())
        say_cursor();
}

/* ---- The menu ---- */

static bool can_resign(void)
{
    return !mp_is_over();
}

static void resign(void)
{
    int side = two_here() ? match.game.now.to_move : match.my_side;

    if (!ui_confirm(ui_tr(BT_ASK_RESIGN)))
        return;
    send(MESSAGE_RESIGN);
    finish(side ^ 1, !two_here() ? BT_YOU_RESIGNED
                     : side == 0 ? BT_WHITE_RESIGNED : BT_BLACK_RESIGNED,
           NULL);
}

static bool can_accept_draw(void)
{
    return !mp_is_over() && phase == OUR_MOVE_OR_DRAW;
}

static bool can_agree_draw(void)
{
    return !mp_is_over() && two_here();
}

static void accept_draw(void)
{
    send(MESSAGE_DRAW_ACCEPT);
    finish(NOBODY, BT_CHESS_AGREED, NULL);
}

static bool can_offer_draw(void)
{
    return !mp_is_over() && phase == THEIR_MOVE;
}

static void offer_draw(void)
{
    send(MESSAGE_DRAW_OFFER);
    phase = THEIR_MOVE_OR_DRAW;
    ui_toast(ui_tr(BT_CHESS_OFFER_SENT));
}

static bool can_swap_sides(void)
{
    return mp_against_computer() && may_move();
}

/* The computer takes our side and moves */
static void swap_sides(void)
{
    match.my_side ^= 1;
    computer_swap(match.my_side ^ 1);
    ui_log("chess: sides swapped, mine %d", match.my_side);
    board.turned = match.my_side == 1;
    picked = -1;
    begin_turn();
}

static const struct menu_row
{
    ui_text_id label;
    bool (*available)(void);    /* NULL: always */
    void (*run)(void);
} menu_rows[] = {
    { BT_RESIGN, can_resign, resign },
    { BT_CHESS_ACCEPT, can_accept_draw, accept_draw },
    { BT_CHESS_AGREE, can_agree_draw, accept_draw },
    { BT_CHESS_OFFER, can_offer_draw, offer_draw },
    { BT_CHESS_SWAP, can_swap_sides, swap_sides },
    { BT_SAVE_GAME, can_save, save_game },
    { BT_LEAVE_GAME, NULL, mp_ask_to_leave },
};

static void game_menu(void)
{
    const char *labels[ARRAYLEN(menu_rows)];
    const struct menu_row *shown[ARRAYLEN(menu_rows)];
    int count = 0, choice;

    for (unsigned i = 0; i < ARRAYLEN(menu_rows); i++)
    {
        const struct menu_row *row = &menu_rows[i];

        if (row->available && !row->available())
            continue;
        labels[count] = ui_tr(row->label);
        shown[count++] = row;
    }
    if (!mp_is_local())
        mp_away();              /* the menu stops the polling */
    choice = ui_choose(ui_tr(BT_CHESS), labels, count, -1);
    if (choice < 0)
        return;
    shown[choice]->run();
    ui_redraw();
}

/* ---- Events ---- */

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

static void play_tick(void)
{
    if (!mp_is_over() && phase == COMPUTERS_MOVE
        && TIME_AFTER(now_ms(), think_at))
        computer_plays();
}

static void play_enter(void)
{
    ui_set_focus(ID_BOARD);
}

static const struct ui_screen play_screen = {
    .name = "chess", .enter = play_enter, .draw = play_draw,
    .event = play_event, .tick = play_tick, .tick_hz = TICK_HZ, .grid = true,
    .keep_awake = true,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const ui_text_id level_names[] = {
        BT_EASY, BT_MEDIUM, BT_HARD, BT_CHESS_1_MIN, BT_CHESS_3_MIN,
    };
    static const struct mp_game_option options[] = {
        { .label = BT_LEVEL, .choices = level_names,
          .count = ARRAYLEN(level_names), .initial = 0, .computer_only = true },
    };
    static const struct mp_game game_info = {
        .id = "chess", .version = 2, .texts = &bluetooth_texts,
        .title = BT_CHESS, .help = BT_CHESS_HELP,
        .about = BT_CHESS_ABOUT,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &play_screen, .start = begin, .message = take_message,
        .saved = &match, .saved_size = sizeof(match), .save = save,
        .restore = restore, .can_record = can_save, .record = save_game,
        .local_label = BT_TWO_HERE,
        .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game_info);
}
