/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "chess_model.h"

/* Steps as (column, row) */
static const int8_t knight_steps[8][2] = { { 1, 2 }, { 2, 1 }, { 2, -1 },
    { 1, -2 }, { -1, -2 }, { -2, -1 }, { -2, 1 }, { -1, 2 } };
/* The first four straight, as a rook goes; the last four diagonal. A king
 * takes one step of any. */
static const int8_t lines[8][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 },
    { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };

static const uint8_t back_row[8] = { CHESS_ROOK, CHESS_KNIGHT, CHESS_BISHOP,
    CHESS_QUEEN, CHESS_KING, CHESS_BISHOP, CHESS_KNIGHT, CHESS_ROOK };

static chess_move scratch[CHESS_MOVES_MAX];

static int square_at(int column, int row)
{
    if (column < 0 || column > 7 || row < 0 || row > 7)
        return -1;
    return column + row * 8;
}

static int step(int square, const int8_t *direction, int distance)
{
    return square_at(square % 8 + direction[0] * distance,
                     square / 8 + direction[1] * distance);
}

static uint8_t colour_of(int side)
{
    return side ? CHESS_BLACK : 0;
}

/* ---- Positions seen ---- */

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static uint32_t hash_of(const struct chess_position *position)
{
    uint32_t hash = mix(0x51ED270Bu + position->to_move
                        + 2u * position->castling
                        + 32u * (uint32_t)(position->en_passant + 1));

    for (int i = 0; i < CHESS_SQUARES; i++)
        if (position->square[i])
            hash ^= mix(0x9E3779B9u + i * 16u + position->square[i]);
    return hash;
}

void chess_forget(struct chess *game)
{
    game->seen_count = 0;
    game->seen[game->seen_count++] = hash_of(&game->now);
}

void chess_start(struct chess *game)
{
    struct chess_position *now = &game->now;

    for (int i = 0; i < CHESS_SQUARES; i++)
        now->square[i] = CHESS_NONE;
    for (int column = 0; column < 8; column++)
    {
        now->square[column] = back_row[column];
        now->square[8 + column] = CHESS_PAWN;
        now->square[48 + column] = CHESS_PAWN | CHESS_BLACK;
        now->square[56 + column] = back_row[column] | CHESS_BLACK;
    }
    now->to_move = 0;
    now->castling = CHESS_WHITE_SHORT | CHESS_WHITE_LONG | CHESS_BLACK_SHORT
                    | CHESS_BLACK_LONG;
    now->en_passant = -1;
    now->quiet = 0;
    chess_forget(game);
}

/* ---- Attacks ---- */

static bool slider_attacks(const struct chess_position *position, int square,
                           int by)
{
    for (int line = 0; line < 8; line++)
    {
        int slider = line < 4 ? CHESS_ROOK : CHESS_BISHOP;

        for (int distance = 1; ; distance++)
        {
            int from = step(square, lines[line], distance);
            uint8_t piece;

            if (from < 0)
                break;
            piece = position->square[from];
            if (!piece)
                continue;
            if (CHESS_SIDE(piece) == by && (CHESS_KIND(piece) == slider
                                         || CHESS_KIND(piece) == CHESS_QUEEN))
                return true;
            break;
        }
    }
    return false;
}

static bool attacked(const struct chess_position *position, int square, int by)
{
    uint8_t colour = colour_of(by);
    int pawn_row = square / 8 + (by ? 1 : -1);

    for (int column = square % 8 - 1; column <= square % 8 + 1; column += 2)
    {
        int from = square_at(column, pawn_row);

        if (from >= 0 && position->square[from] == (CHESS_PAWN | colour))
            return true;
    }
    for (int i = 0; i < 8; i++)
    {
        int knight = step(square, knight_steps[i], 1);
        int king = step(square, lines[i], 1);

        if (knight >= 0 && position->square[knight] == (CHESS_KNIGHT | colour))
            return true;
        if (king >= 0 && position->square[king] == (CHESS_KING | colour))
            return true;
    }
    return slider_attacks(position, square, by);
}

static bool king_attacked(const struct chess_position *position, int side)
{
    for (int i = 0; i < CHESS_SQUARES; i++)
        if (position->square[i] == (CHESS_KING | colour_of(side)))
            return attacked(position, i, !side);
    return false;
}

bool chess_in_check(const struct chess_position *position)
{
    return king_attacked(position, position->to_move);
}

/* ---- Moves, not yet checked for the own king ---- */

struct move_list
{
    chess_move *moves;
    int count;
};

static void add(struct move_list *list, int from, int to, int kind)
{
    if (list->count < CHESS_MOVES_MAX)
        list->moves[list->count++] = CHESS_MOVE(from, to, kind);
}

static void add_pawn_move(struct move_list *list, int from, int to)
{
    static const uint8_t promotions[] = { CHESS_QUEEN, CHESS_ROOK,
                                          CHESS_BISHOP, CHESS_KNIGHT };

    if (to / 8 != 0 && to / 8 != 7)
        add(list, from, to, CHESS_NONE);
    else
        for (unsigned i = 0; i < sizeof(promotions); i++)
            add(list, from, to, promotions[i]);
}

static void pawn_moves(const struct chess_position *position, int from,
                       struct move_list *list)
{
    int side = position->to_move, forward = side ? -1 : 1;
    int one = square_at(from % 8, from / 8 + forward);
    int two = square_at(from % 8, from / 8 + 2 * forward);

    if (one >= 0 && !position->square[one])
    {
        add_pawn_move(list, from, one);
        if (from / 8 == (side ? 6 : 1) && !position->square[two])
            add(list, from, two, CHESS_NONE);
    }
    for (int column = from % 8 - 1; column <= from % 8 + 1; column += 2)
    {
        int to = square_at(column, from / 8 + forward);

        if (to < 0)
            continue;
        if ((position->square[to] && CHESS_SIDE(position->square[to]) != side)
            || to == position->en_passant)
            add_pawn_move(list, from, to);
    }
}

static void piece_moves(const struct chess_position *position, int from,
                        struct move_list *list)
{
    uint8_t piece = position->square[from];
    int kind = CHESS_KIND(piece);
    bool slides = kind != CHESS_KNIGHT && kind != CHESS_KING;
    int first = kind == CHESS_BISHOP ? 4 : 0;
    int last = kind == CHESS_ROOK ? 4 : 8;

    for (int i = first; i < last; i++)
    {
        const int8_t *direction = kind == CHESS_KNIGHT ? knight_steps[i]
                                                       : lines[i];

        for (int distance = 1; distance == 1 || slides; distance++)
        {
            int to = step(from, direction, distance);

            if (to < 0)
                break;
            if (position->square[to]
                && CHESS_SIDE(position->square[to]) == CHESS_SIDE(piece))
                break;
            add(list, from, to, CHESS_NONE);
            if (position->square[to])
                break;
        }
    }
}

/* Squares between the king and the rook empty, and none it crosses attacked */
static void castling_moves(const struct chess_position *position,
                           struct move_list *list)
{
    int side = position->to_move, home = side * 56, king = home + 4;
    uint8_t colour = colour_of(side);
    uint8_t rights = position->castling >> (2 * side);

    if (position->square[king] != (CHESS_KING | colour)
        || attacked(position, king, !side))
        return;
    if ((rights & CHESS_WHITE_SHORT) && !position->square[home + 5]
        && !position->square[home + 6]
        && position->square[home + 7] == (CHESS_ROOK | colour)
        && !attacked(position, home + 5, !side))
        add(list, king, home + 6, CHESS_NONE);
    if ((rights & CHESS_WHITE_LONG) && !position->square[home + 3]
        && !position->square[home + 2] && !position->square[home + 1]
        && position->square[home] == (CHESS_ROOK | colour)
        && !attacked(position, home + 3, !side))
        add(list, king, home + 2, CHESS_NONE);
}

/* ---- Making a move ---- */

static uint8_t rights_lost_at(int square)
{
    switch (square)
    {
    case 0:  return CHESS_WHITE_LONG;
    case 4:  return CHESS_WHITE_LONG | CHESS_WHITE_SHORT;
    case 7:  return CHESS_WHITE_SHORT;
    case 56: return CHESS_BLACK_LONG;
    case 60: return CHESS_BLACK_LONG | CHESS_BLACK_SHORT;
    case 63: return CHESS_BLACK_SHORT;
    default: return 0;
    }
}

/* The square passed over, if a pawn of the other side could take there */
static int en_passant_after(const struct chess_position *position, int from,
                            int to)
{
    uint8_t their_pawn = CHESS_PAWN | colour_of(!position->to_move);

    for (int column = to % 8 - 1; column <= to % 8 + 1; column += 2)
    {
        int beside = square_at(column, to / 8);

        if (beside >= 0 && position->square[beside] == their_pawn)
            return (from + to) / 2;
    }
    return -1;
}

static void apply(struct chess_position *position, chess_move move)
{
    int from = CHESS_FROM(move), to = CHESS_TO(move);
    uint8_t piece = position->square[from], taken = position->square[to];
    int kind = CHESS_KIND(piece), home = from - from % 8;

    position->square[from] = CHESS_NONE;
    if (kind == CHESS_PAWN && to == position->en_passant)
    {
        position->square[to + (position->to_move ? 8 : -8)] = CHESS_NONE;
        taken = CHESS_PAWN;
    }
    position->square[to] = CHESS_PROMOTION(move)
        ? CHESS_PROMOTION(move) | (piece & CHESS_BLACK) : piece;
    if (kind == CHESS_KING && (to - from == 2 || from - to == 2))
    {
        int rook_from = to > from ? home + 7 : home;
        int rook_to = to > from ? home + 5 : home + 3;

        position->square[rook_to] = position->square[rook_from];
        position->square[rook_from] = CHESS_NONE;
    }
    position->en_passant = kind == CHESS_PAWN && (to - from == 16
                                                  || from - to == 16)
        ? en_passant_after(position, from, to) : -1;
    position->castling &= ~(rights_lost_at(from) | rights_lost_at(to));
    position->quiet = kind == CHESS_PAWN || taken ? 0 : position->quiet + 1;
    position->to_move ^= 1;
}

int chess_moves(const struct chess_position *position, chess_move *moves)
{
    struct move_list list = { moves, 0 };
    int legal = 0;

    for (int from = 0; from < CHESS_SQUARES; from++)
    {
        uint8_t piece = position->square[from];

        if (!piece || CHESS_SIDE(piece) != position->to_move)
            continue;
        if (CHESS_KIND(piece) == CHESS_PAWN)
            pawn_moves(position, from, &list);
        else
            piece_moves(position, from, &list);
    }
    castling_moves(position, &list);
    for (int i = 0; i < list.count; i++)
    {
        struct chess_position next = *position;

        apply(&next, moves[i]);
        if (!king_attacked(&next, position->to_move))
            moves[legal++] = moves[i];
    }
    return legal;
}

bool chess_is_legal(const struct chess_position *position, chess_move move)
{
    int count = chess_moves(position, scratch);

    for (int i = 0; i < count; i++)
        if (scratch[i] == move)
            return true;
    return false;
}

bool chess_promotes(const struct chess_position *position, int from, int to)
{
    return CHESS_KIND(position->square[from]) == CHESS_PAWN
           && (to / 8 == 0 || to / 8 == 7);
}

void chess_play(struct chess *game, chess_move move)
{
    apply(&game->now, move);
    if (game->now.quiet == 0 || game->seen_count == CHESS_SEEN_MAX)
        game->seen_count = 0;   /* what was before can't come back */
    game->seen[game->seen_count++] = hash_of(&game->now);
}

/* ---- The end ---- */

static int times_seen(const struct chess *game)
{
    uint32_t now = game->seen[game->seen_count - 1];
    int count = 0;

    for (int i = 0; i < game->seen_count; i++)
        count += game->seen[i] == now;
    return count;
}

/* Only kings, with one knight or bishops all on squares of one colour */
static bool no_mating_material(const struct chess_position *position)
{
    int knights = 0, bishops[2] = { 0, 0 };

    for (int i = 0; i < CHESS_SQUARES; i++)
    {
        int kind = CHESS_KIND(position->square[i]);

        if (kind == CHESS_PAWN || kind == CHESS_ROOK || kind == CHESS_QUEEN)
            return false;
        if (kind == CHESS_KNIGHT)
            knights++;
        else if (kind == CHESS_BISHOP)
            bishops[(i % 8 + i / 8) % 2]++;
    }
    if (knights + bishops[0] + bishops[1] <= 1)
        return true;
    return knights == 0 && (bishops[0] == 0 || bishops[1] == 0);
}

enum chess_end chess_end(const struct chess *game)
{
    if (chess_moves(&game->now, scratch) == 0)
        return chess_in_check(&game->now) ? CHESS_CHECKMATE : CHESS_STALEMATE;
    if (game->now.quiet >= 100)
        return CHESS_FIFTY_MOVES;
    if (times_seen(game) >= 3)
        return CHESS_REPETITION;
    if (no_mating_material(&game->now))
        return CHESS_NO_MATERIAL;
    return CHESS_PLAYING;
}

/* ---- From outside ---- */

static const char kind_letters[] = " pnbrqk";

static bool is_piece(uint8_t piece)
{
    return !(piece & ~(7 | CHESS_BLACK)) && CHESS_KIND(piece) >= CHESS_PAWN
           && CHESS_KIND(piece) <= CHESS_KING;
}

/* Only pieces that there are, and one king each */
static bool has_sound_pieces(const struct chess_position *position)
{
    int kings[2] = { 0, 0 };

    for (int i = 0; i < CHESS_SQUARES; i++)
    {
        uint8_t piece = position->square[i];

        if (piece && !is_piece(piece))
            return false;
        if (CHESS_KIND(piece) == CHESS_KING)
            kings[CHESS_SIDE(piece)]++;
    }
    return kings[0] == 1 && kings[1] == 1;
}

bool chess_can_go_on(const struct chess *game)
{
    const struct chess_position *now = &game->now;

    if (now->to_move > 1 || now->castling > 15 || game->seen_count < 1
        || game->seen_count > CHESS_SEEN_MAX)
        return false;
    /* a pawn passes over the third row or the sixth */
    if (now->en_passant != -1
        && (now->en_passant < 16 || now->en_passant > 47))
        return false;
    return has_sound_pieces(now) && chess_end(game) == CHESS_PLAYING;
}

void chess_move_text(chess_move move, char *text)
{
    int from = CHESS_FROM(move), to = CHESS_TO(move);

    text[0] = 'a' + from % 8;
    text[1] = '1' + from / 8;
    text[2] = 'a' + to % 8;
    text[3] = '1' + to / 8;
    text[4] = CHESS_PROMOTION(move) ? kind_letters[CHESS_PROMOTION(move)]
                                    : '\0';
    text[5] = '\0';
}

static int kind_from_letter(char letter)
{
    for (int kind = CHESS_KNIGHT; kind < CHESS_KING; kind++)
        if (kind_letters[kind] == letter)
            return kind;
    return CHESS_QUEEN;
}

/* "e4" as a square, or -1 */
static int square_from_text(const char *text)
{
    if (text[0] < 'a' || text[0] > 'h' || text[1] < '1' || text[1] > '8')
        return -1;
    return square_at(text[0] - 'a', text[1] - '1');
}

chess_move chess_move_from_text(const struct chess_position *position,
                                const char *text)
{
    int from = square_from_text(text);
    int to = from < 0 ? -1 : square_from_text(text + 2);
    chess_move move;

    if (to < 0)
        return CHESS_NO_MOVE;
    move = CHESS_MOVE(from, to, CHESS_NONE);
    if (chess_promotes(position, from, to))
        move = CHESS_MOVE(from, to, kind_from_letter(text[4]));
    return chess_is_legal(position, move) ? move : CHESS_NO_MOVE;
}
