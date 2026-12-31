/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "san.h"

#define COMPACT_SIZE 8          /* "Qa1b2" or "e7d8Q", and some room */

/* What a text asks for; -1 where it says nothing */
struct wanted
{
    int kind;                   /* CHESS_NONE: any, "g1f3" */
    int from_column, from_row, to, promotion;
    int castles_to;             /* a column, or -1 */
};

/* ---- Reading ---- */

static bool is_file(char c)
{
    return c >= 'a' && c <= 'h';
}

static bool is_rank(char c)
{
    return c >= '1' && c <= '8';
}

/* The letters and digits that matter. Returns their number, or -1. */
static int make_compact(const char *text, char *compact)
{
    static const char ignored[] = "x:-+#=/.";
    int length = 0;

    for (; *text; text++)
    {
        bool skip = false;

        for (int i = 0; ignored[i]; i++)
            skip = skip || *text == ignored[i];
        if (skip)
            continue;
        if (length == COMPACT_SIZE - 1)
            return -1;
        compact[length++] = *text;
    }
    /* "exd6ep" */
    if (length > 4 && compact[length - 2] == 'e' && compact[length - 1] == 'p')
        length -= 2;
    compact[length] = '\0';
    return length;
}

static int kind_of(char letter)
{
    static const char letters[] = "?PNBRQK";

    for (int kind = CHESS_PAWN; kind <= CHESS_KING; kind++)
        if (letters[kind] == letter)
            return kind;
    return CHESS_NONE;
}

static bool read_castling(const char *compact, int length,
                          struct wanted *wanted)
{
    if (length != 2 && length != 3)
        return false;
    for (int i = 0; i < length; i++)
        if (compact[i] != 'O' && compact[i] != '0' && compact[i] != 'o')
            return false;
    wanted->kind = CHESS_KING;
    wanted->castles_to = length == 2 ? 6 : 2;
    return true;
}

/* The piece a pawn becomes is the last letter, behind a rank */
static int read_promotion(const char *compact, int *length)
{
    char last = compact[*length - 1];
    int kind = kind_of(last >= 'a' ? last - 'a' + 'A' : last);

    if (*length < 3 || !is_rank(compact[*length - 2]) || kind < CHESS_KNIGHT
        || kind > CHESS_QUEEN)
        return CHESS_NONE;
    (*length)--;
    return kind;
}

static bool read_move(const char *text, struct wanted *wanted)
{
    char compact[COMPACT_SIZE];
    int length = make_compact(text, compact), at = 0;

    *wanted = (struct wanted) { CHESS_PAWN, -1, -1, -1, CHESS_NONE, -1 };
    if (length < 2)
        return false;
    if (read_castling(compact, length, wanted))
        return true;
    if (kind_of(compact[0]))
        wanted->kind = kind_of(compact[at++]);
    wanted->promotion = read_promotion(compact, &length);
    if (length - at > 2 && is_file(compact[at]))
        wanted->from_column = compact[at++] - 'a';
    if (length - at > 2 && is_rank(compact[at]))
        wanted->from_row = compact[at++] - '1';
    if (length - at != 2 || !is_file(compact[at]) || !is_rank(compact[at + 1]))
        return false;
    if (is_file(compact[0]) && wanted->from_row >= 0)
        wanted->kind = CHESS_NONE;
    wanted->to = compact[at] - 'a' + (compact[at + 1] - '1') * 8;
    return true;
}

static bool is_castling(int kind, chess_move move)
{
    int step = CHESS_TO(move) - CHESS_FROM(move);

    return kind == CHESS_KING && (step == 2 || step == -2);
}

static bool fits(const struct chess_position *position, chess_move move,
                 const struct wanted *wanted)
{
    int from = CHESS_FROM(move), to = CHESS_TO(move);
    int kind = CHESS_KIND(position->square[from]);
    int promotion = CHESS_PROMOTION(move);

    if (wanted->kind && kind != wanted->kind)
        return false;
    if (wanted->castles_to >= 0)
        return is_castling(kind, move) && to % 8 == wanted->castles_to;
    /* without a piece named, a pawn becomes a queen */
    if (promotion && !wanted->promotion ? promotion != CHESS_QUEEN
                                        : promotion != wanted->promotion)
        return false;
    return to == wanted->to
           && (wanted->from_column < 0 || from % 8 == wanted->from_column)
           && (wanted->from_row < 0 || from / 8 == wanted->from_row);
}

bool san_find(const struct chess_position *position, const char *text,
              chess_move *move)
{
    static chess_move moves[CHESS_MOVES_MAX];
    struct wanted wanted;
    int count, found = 0;

    if (!read_move(text, &wanted))
        return false;
    count = chess_moves(position, moves);
    for (int i = 0; i < count; i++)
        if (fits(position, moves[i], &wanted))
        {
            *move = moves[i];
            found++;
        }
    return found == 1;
}

/* ---- Writing ---- */

static char *add(char *text, const char *more)
{
    while (*more)
        *text++ = *more++;
    *text = '\0';
    return text;
}

static char *add_square(char *text, int square)
{
    *text++ = 'a' + square % 8;
    *text++ = '1' + square / 8;
    *text = '\0';
    return text;
}

static bool takes(const struct chess_position *position, chess_move move)
{
    int from = CHESS_FROM(move), to = CHESS_TO(move);

    return position->square[to]
           || (CHESS_KIND(position->square[from]) == CHESS_PAWN
               && from % 8 != to % 8);
}

/* The column, the row or both, if another piece of the kind could go there */
static char *add_origin(char *text, const struct chess_position *position,
                        chess_move move)
{
    int from = CHESS_FROM(move), to = CHESS_TO(move);
    bool others = false, same_column = false, same_row = false;

    for (int other = 0; other < CHESS_SQUARES; other++)
    {
        if (other == from || position->square[other] != position->square[from]
            || !chess_is_legal(position, CHESS_MOVE(other, to, CHESS_NONE)))
            continue;
        others = true;
        same_column = same_column || other % 8 == from % 8;
        same_row = same_row || other / 8 == from / 8;
    }
    if (others && (!same_column || same_row))
        *text++ = 'a' + from % 8;
    if (same_column)
        *text++ = '1' + from / 8;
    return text;
}

/* "" or what the side that is to move now finds */
static const char *check_text(const struct chess *game, const char *check,
                              const char *mate)
{
    if (!chess_in_check(&game->now))
        return "";
    return chess_end(game) == CHESS_CHECKMATE ? mate : check;
}

void san_play(struct chess *game, chess_move move, char *text)
{
    static const char letters[] = " PNBRQK";
    const struct chess_position *position = &game->now;
    int from = CHESS_FROM(move), kind = CHESS_KIND(position->square[from]);

    if (is_castling(kind, move))
        text = add(text, CHESS_TO(move) % 8 == 6 ? "O-O" : "O-O-O");
    else
    {
        if (kind != CHESS_PAWN)
        {
            *text++ = letters[kind];
            text = add_origin(text, position, move);
        }
        else if (takes(position, move))
            *text++ = 'a' + from % 8;
        if (takes(position, move))
            *text++ = 'x';
        text = add_square(text, CHESS_TO(move));
    }
    if (CHESS_PROMOTION(move))
    {
        *text++ = '=';
        *text++ = letters[CHESS_PROMOTION(move)];
    }
    chess_play(game, move);
    add(text, check_text(game, "+", "#"));
}

static struct chess after;          /* big for a stack */

void san_write(const struct chess *before, chess_move move, char *text)
{
    after = *before;
    san_play(&after, move, text);
}

void san_describe(const struct chess *before, chess_move move,
                  struct san_parts *parts)
{
    const struct chess_position *position = &before->now;
    int from = CHESS_FROM(move), to = CHESS_TO(move);

    *parts = (struct san_parts){ .castling = SAN_NO_CASTLING };
    parts->kind = CHESS_KIND(position->square[from]);
    if (is_castling(parts->kind, move))
        parts->castling = to % 8 == 6 ? SAN_KING_SIDE : SAN_QUEEN_SIDE;
    else if (takes(position, move))
    {
        parts->taken = CHESS_KIND(position->square[to]);
        parts->in_passing = !parts->taken;
        if (parts->in_passing)
            parts->taken = CHESS_PAWN;
    }
    add_square(parts->square, to);
    parts->promotion = CHESS_PROMOTION(move);
    after = *before;
    chess_play(&after, move);
    parts->check = chess_in_check(&after.now);
    parts->mate = parts->check && chess_end(&after) == CHESS_CHECKMATE;
}
