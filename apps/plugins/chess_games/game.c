/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game: the position after some of its moves, and what is said about them */
#include "chess_games.h"
#include "../bluetooth/chess/chess_pieces.h"
#include "../bluetooth/chess/san.h"
#include "pgn.h"
#include "lang.h"

#define RECENT_MOVES    3       /* in the line of moves */

static struct pgn_game game;
static struct chess shown;      /* after `ply` moves */
static int ply;

static char recent[RECENT_MOVES][SAN_SIZE + 2];     /* the last one last */
static struct san_parts last_move;

static void draw_piece(struct rect r, int place);
static int square_marks(int place);

struct mp_board game_board = {
    .style = MP_BOARD_SQUARES, .columns = 8, .rows = 8,
    .id = RECORDS_BOARD_ID, .draw_piece = draw_piece, .marks = square_marks,
    .cursor = -1,               /* nothing is chosen on it */
};

void game_name_colors(void)
{
    ui_color light = records_wood(false), dark = records_wood(true);
    const ui_color colors[] = {
        light, dark, mp_board_light_piece(), mp_board_dark_piece(),
        ui_mix(light, ui_colors.accent, 30), ui_mix(dark, ui_colors.accent, 30),
        ui_mix(light, ui_colors.negative, 55),
        ui_mix(dark, ui_colors.negative, 55),
        ui_mix(mp_board_light_piece(), 0x000000, 70),
        ui_mix(mp_board_dark_piece(), 0xFFFFFF, 30),
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* ---- Reading and moving ---- */

void game_start(uint32_t start)
{
    pgn_game_start(&game, &records_text, start);
    pgn_read_tags(&records_text, start, &game.tags);
    ply = 0;
}

void game_step(void)
{
    pgn_game_step(&game);
}

bool game_is_read(void)
{
    return game.is_done;
}

int game_plies(void)
{
    return game.plies;
}

static void play_next(bool is_near)
{
    chess_move move = game.moves[ply];

    if (is_near)
    {
        rb->memmove(recent[0], recent[1], sizeof(recent) - sizeof(recent[0]));
        san_write(&shown, move, recent[RECENT_MOVES - 1]);
        rb->strlcat(recent[RECENT_MOVES - 1], pgn_mark_text(game.marks[ply]),
                    sizeof(recent[0]));
        san_describe(&shown, move, &last_move);
    }
    chess_play(&shown, move);
    ply++;
}

/* Back is from the start again: that is exact, and quick enough. A tag may
 * have set the start up meanwhile. */
void game_set_ply(int target)
{
    if (target < ply || ply == 0)
    {
        shown = game.start;
        ply = 0;
    }
    while (ply < target)
        play_next(target - ply <= RECENT_MOVES);
}

/* ---- A move in words ---- */

static const char *piece_name(int kind)
{
    static const ui_text_id names[] = {
        [CHESS_PAWN] = CHESS_PIECE_PAWN, [CHESS_KNIGHT] = CHESS_PIECE_KNIGHT,
        [CHESS_BISHOP] = CHESS_PIECE_BISHOP, [CHESS_ROOK] = CHESS_PIECE_ROOK,
        [CHESS_QUEEN] = CHESS_PIECE_QUEEN, [CHESS_KING] = CHESS_PIECE_KING,
    };

    return ui_tr(names[kind]);
}

/* The move alone, without what follows it */
static void write_action(char *out, size_t size, const struct san_parts *move)
{
    if (move->castling)
        rb->strlcpy(out, ui_tr(move->castling == SAN_KING_SIDE
                               ? CHESS_SAID_CASTLES_KING
                               : CHESS_SAID_CASTLES_QUEEN), size);
    else if (move->taken)
        ui_format(out, size,
                  ui_tr(move->in_passing ? CHESS_SAID_IN_PASSING
                                         : CHESS_SAID_TAKES),
                  piece_name(move->kind), piece_name(move->taken),
                  move->square);
    else
        ui_format(out, size, ui_tr(CHESS_SAID_TO), piece_name(move->kind),
                  move->square);
    if (out[0] >= 'a' && out[0] <= 'z')
        out[0] += 'A' - 'a';
}

/* "Knight takes bishop on d7, check" */
static void write_move(char *out, size_t size, const struct san_parts *move)
{
    char action[128], promoted[128];

    write_action(action, sizeof(action), move);
    if (move->promotion)
        ui_format(promoted, sizeof(promoted), ui_tr(CHESS_SAID_PROMOTES),
                  action, piece_name(move->promotion));
    else
        rb->strlcpy(promoted, action, sizeof(promoted));
    if (move->check)
        ui_format(out, size, ui_tr(move->mate ? CHESS_SAID_MATE
                                              : CHESS_SAID_CHECK), promoted);
    else
        rb->strlcpy(out, promoted, size);
}

/* ---- Texts ---- */

/* "12. Nf3", "12... Nf6", or without the number behind White's move */
static void add_move(char *line, int size, int index, const char *text,
                     bool with_number)
{
    int side = pgn_side(&game, index), used = rb->strlen(line);

    if (with_number || side == 0)
        rb->snprintf(line + used, size - used, "%s%d%s %s", used ? " " : "",
                     pgn_move_number(&game, index), side ? "..." : ".", text);
    else
        rb->snprintf(line + used, size - used, "%s%s", used ? " " : "", text);
}

/* As many of the moves before the last as fit beside it */
static void write_moves_line(struct records_texts *texts)
{
    int first = MAX(ply - RECENT_MOVES, 0);

    for (; ; first++)
    {
        texts->earlier[0] = texts->latest[0] = '\0';
        for (int i = first; i < ply - 1; i++)
            add_move(texts->earlier, sizeof(texts->earlier), i,
                     recent[RECENT_MOVES - ply + i], i == first);
        add_move(texts->latest, sizeof(texts->latest), ply - 1,
                 recent[RECENT_MOVES - 1], first == ply - 1);
        if (first == ply - 1
            || ui_text_width(texts->earlier) + ui_text_width(texts->latest)
               <= texts->room)
            return;
    }
}

static void write_count(char *text, int size)
{
    int count = (game.plies + 1) / 2;

    if (!game.is_done)
        rb->strlcpy(text, ui_tr(RECORDS_READING), size);
    else
        rb->snprintf(text, size, ui_plural(CHESS_COUNT_MOVES, count), count);
}

static ui_text_id result_text(void)
{
    static const ui_text_id results[] = {
        [PGN_UNKNOWN] = RECORDS_THE_END, [PGN_WHITE_WON] = CHESS_RESULT_WHITE,
        [PGN_BLACK_WON] = CHESS_RESULT_BLACK,
        [PGN_DRAW] = CHESS_RESULT_DRAW,
    };

    return results[game.tags.result];
}

/* The result of a game that ends in checkmate */
static ui_text_id mate_text(void)
{
    static const ui_text_id results[] = {
        [PGN_UNKNOWN] = CHESS_END_BY_MATE,
        [PGN_WHITE_WON] = CHESS_WHITE_BY_MATE,
        [PGN_BLACK_WON] = CHESS_BLACK_BY_MATE,
        [PGN_DRAW] = CHESS_RESULT_DRAW,
    };

    return results[game.tags.result];
}

/* Why the moves end before the game does */
static void write_problem(struct text_writer *writer)
{
    char text[160], word[PGN_WORD_SIZE + 2];

    if (game.problem == PGN_BAD_MOVE)
    {
        rb->snprintf(word, sizeof(word), "\"%s\"", game.problem_word);
        rb->snprintf(text, sizeof(text), ui_tr(CHESS_BAD_MOVE), word);
    }
    else if (game.problem == PGN_TOO_LONG)
        rb->snprintf(text, sizeof(text), ui_tr(CHESS_FIRST_MOVES),
                     PGN_PLIES_MAX / 2);
    else
        rb->strlcpy(text, ui_tr(game.problem == PGN_BAD_POSITION
                                ? CHESS_BAD_POSITION : RECORDS_REST_UNREAD),
                    sizeof(text));
    text_write_string(writer, text);
}

static void write_occasion(struct text_writer *writer)
{
    char occasion[PGN_NAME_SIZE + 24];

    records_write_parts(occasion, sizeof(occasion), game.tags.event,
                        game.tags.date);
    text_write_string(writer, occasion);
}

/* How it ended, or why the moves end before the game does */
static void write_end(struct text_writer *writer)
{
    if (game.problem)
    {
        write_problem(writer);
        return;
    }
    text_write_string(writer, ui_tr(chess_end(&shown) == CHESS_CHECKMATE
                                    ? mate_text() : result_text()));
}

/* A comment may be cut: the end comes before it */
void game_write_texts(int at, struct records_texts *texts)
{
    bool is_end = game.is_done && at == game.plies;
    struct text_writer writer;
    char words[128];            /* the last move */

    if (at > 0)
    {
        write_move(words, sizeof(words), &last_move);
        write_moves_line(texts);
        rb->snprintf(texts->spoken, sizeof(texts->spoken), "%d, %s, %s",
                     pgn_move_number(&game, at - 1),
                     ui_tr(pgn_side(&game, at - 1) ? CHESS_TAG_BLACK
                                                   : CHESS_TAG_WHITE), words);
    }
    else
        write_count(texts->latest, sizeof(texts->latest));
    text_writer_start(&writer, texts->caption, sizeof(texts->caption));
    texts->has_comment = game.comments[at] != 0;
    if (is_end)
        write_end(&writer);
    else if (!texts->has_comment && at > 0)
        text_write_string(&writer, words);
    else if (!texts->has_comment)
        write_occasion(&writer);
    if (!texts->has_comment)
        return;
    if (is_end)
    {
        text_write_string(&writer, ".");
        texts->caption[writer.length++] = ' ';
    }
    pgn_comment(&game, at, texts->caption + writer.length,
                sizeof(texts->caption) - writer.length);
}

bool game_read_comment(int at, char *out, int size)
{
    return pgn_comment(&game, at, out, size);
}

bool game_has_long_texts(void)
{
    return game.has_comments || game.problem;
}

void game_read_name(int side, char *name, int size)
{
    records_short_name(records_known_name(side ? game.tags.black
                                               : game.tags.white), name, size);
}

void game_write_details(struct text_writer *writer)
{
    const struct pgn_tags *tags = &game.tags;

    records_write_line(writer, CHESS_TAG_WHITE, records_known_name(tags->white),
                       tags->white_elo);
    records_write_line(writer, CHESS_TAG_BLACK, records_known_name(tags->black),
                       tags->black_elo);
    records_write_line(writer, RECORDS_TAG_RESULT,
                       ui_tr(tags->result ? result_text() : RECORDS_UNKNOWN),
                       "");
    records_write_line(writer, RECORDS_TAG_EVENT, tags->event, "");
    records_write_line(writer, RECORDS_TAG_ROUND, tags->round, "");
    records_write_line(writer, RECORDS_TAG_PLACE, tags->site, "");
    records_write_line(writer, LANG_DATE, tags->date, "");
    records_write_line(writer, CHESS_TAG_OPENING, tags->opening, "");
}

/* ---- The board ---- */

static int square_marks(int place)
{
    chess_move last;
    int marks = 0;

    if (ply > 0)
    {
        last = game.moves[ply - 1];
        if (place == CHESS_FROM(last) || place == CHESS_TO(last))
            marks |= MP_MARK_LAST;
    }
    if (shown.now.square[place] == (CHESS_KING | (shown.now.to_move
                                                  ? CHESS_BLACK : 0))
        && chess_in_check(&shown.now))
        marks |= MP_MARK_ALERT;
    return marks;
}

static void draw_piece(struct rect r, int place)
{
    int inset = MAX(1, r.w / 12);

    chess_draw_piece(rect_inset(r, inset, inset), shown.now.square[place]);
}

/* What of a square shows, to draw only those again that change */
int game_square_look(int square)
{
    return shown.now.square[square] | square_marks(square) << 8;
}

void game_draw_board(struct rect r)
{
    mp_board_draw(&game_board, r);
}
