/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "checkers_model.h"

#define MEN_EACH        12
#define WIN_SCORE       20000   /* less the moves until it: sooner is better */
#define INFINITE        30000
#define PLY_MAX         40      /* jumps go on being looked at to here */
#define HURRIED_NODES   500     /* it looks at so many all the same */
#define POOL_MOVES      512     /* the search's moves, all plies together */

/* Diagonal steps (column, row): the first two are forward for the first
 * player, the last two for the second */
static const int8_t steps[4][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, -1 } };

int checkers_square_at(int column, int row)
{
    if (column < 0 || column >= CHECKERS_SIDE || row < 0
        || row >= CHECKERS_SIDE || (column + row) % 2 != 0)
        return -1;
    return row * 4 + column / 2;
}

void checkers_place(int square, int *column, int *row)
{
    *row = square / 4;
    *column = square % 4 * 2 + *row % 2;
}

int checkers_side_of(uint8_t piece)
{
    return piece & CHECKERS_SECOND ? 1 : 0;
}

void checkers_start(struct checkers *game)
{
    for (int i = 0; i < CHECKERS_SQUARES; i++)
        game->square[i] = i < MEN_EACH ? CHECKERS_PIECE
                        : i >= CHECKERS_SQUARES - MEN_EACH
                            ? CHECKERS_PIECE | CHECKERS_SECOND : 0;
    game->to_move = 0;
    game->quiet = 0;
}

/* ---- Moves ---- */

static bool may_go(uint8_t piece, int step)
{
    return (piece & CHECKERS_KING)
        || (steps[step][1] > 0) == (checkers_side_of(piece) == 0);
}

/* The square `distance` steps away, or -1 off the board */
static int neighbour(int square, int step, int distance)
{
    int column, row;

    checkers_place(square, &column, &row);
    return checkers_square_at(column + steps[step][0] * distance,
                              row + steps[step][1] * distance);
}

static bool crowns(uint8_t piece, int square)
{
    int far_row = checkers_side_of(piece) == 0 ? CHECKERS_SIDE - 1 : 0;

    return !(piece & CHECKERS_KING) && square / 4 == far_row;
}

static bool is_jump(int from, int to)
{
    int difference = from / 4 - to / 4;

    return difference == 2 || difference == -2;
}

static int jumped(int from, int to)
{
    int from_column, from_row, to_column, to_row;

    checkers_place(from, &from_column, &from_row);
    checkers_place(to, &to_column, &to_row);
    return checkers_square_at((from_column + to_column) / 2,
                              (from_row + to_row) / 2);
}

struct move_list
{
    struct checkers_move *moves;
    int count, max;
};

static void add(struct move_list *list, const struct checkers_move *move)
{
    if (list->count < list->max)
        list->moves[list->count++] = *move;
}

/* A jump goes on from `square`, the pieces it took so far off `board` */
static void jumps_from(uint8_t *board, int square, uint8_t piece,
                       struct checkers_move *move, struct move_list *list)
{
    bool further = false;

    for (int step = 0; step < 4 && move->length < CHECKERS_PATH_MAX; step++)
    {
        int over = neighbour(square, step, 1);
        int landing = neighbour(square, step, 2);
        uint8_t taken;

        if (!may_go(piece, step) || landing < 0 || board[landing] != 0
            || board[over] == 0
            || checkers_side_of(board[over]) == checkers_side_of(piece))
            continue;
        further = true;
        taken = board[over];
        board[over] = 0;
        move->to[move->length++] = landing;
        if (crowns(piece, landing))
            add(list, move);
        else
            jumps_from(board, landing, piece, move, list);
        move->length--;
        board[over] = taken;
    }
    if (!further && move->length > 0)
        add(list, move);
}

static void steps_from(const uint8_t *board, int from,
                       struct move_list *list)
{
    struct checkers_move move = { .from = from, .length = 1 };

    for (int step = 0; step < 4; step++)
    {
        int to = neighbour(from, step, 1);

        if (!may_go(board[from], step) || to < 0 || board[to] != 0)
            continue;
        move.to[0] = to;
        add(list, &move);
    }
}

static int generate(const struct checkers *game, struct checkers_move *moves,
                    int max)
{
    struct move_list list = { moves, 0, max };
    uint8_t board[CHECKERS_SQUARES];
    struct checkers_move move;

    for (int i = 0; i < CHECKERS_SQUARES; i++)
        board[i] = game->square[i];
    for (int from = 0; from < CHECKERS_SQUARES; from++)
    {
        uint8_t piece = board[from];

        if (piece == 0 || checkers_side_of(piece) != game->to_move)
            continue;
        move.from = from;
        move.length = 0;
        board[from] = 0;        /* a king may come back over its own square */
        jumps_from(board, from, piece, &move, &list);
        board[from] = piece;
    }
    if (list.count > 0)
        return list.count;      /* taking is compulsory */
    for (int from = 0; from < CHECKERS_SQUARES; from++)
        if (board[from] != 0 && checkers_side_of(board[from]) == game->to_move)
            steps_from(board, from, &list);
    return list.count;
}

int checkers_moves(const struct checkers *game, struct checkers_move *moves)
{
    return generate(game, moves, CHECKERS_MOVES_MAX);
}

static bool same_move(const struct checkers_move *a,
                      const struct checkers_move *b)
{
    if (a->from != b->from || a->length != b->length)
        return false;
    for (int i = 0; i < a->length; i++)
        if (a->to[i] != b->to[i])
            return false;
    return true;
}

bool checkers_is_legal(const struct checkers *game,
                       const struct checkers_move *move)
{
    static struct checkers_move moves[CHECKERS_MOVES_MAX];
    int count = checkers_moves(game, moves);

    for (int i = 0; i < count; i++)
        if (same_move(&moves[i], move))
            return true;
    return false;
}

void checkers_play(struct checkers *game, const struct checkers_move *move)
{
    uint8_t piece = game->square[move->from];
    int at = move->from;
    bool took = false;

    game->square[at] = 0;
    for (int i = 0; i < move->length; i++)
    {
        if (is_jump(at, move->to[i]))
        {
            game->square[jumped(at, move->to[i])] = 0;
            took = true;
        }
        at = move->to[i];
    }
    game->quiet = took || !(piece & CHECKERS_KING) ? 0 : game->quiet + 1;
    if (crowns(piece, at))
        piece |= CHECKERS_KING;
    game->square[at] = piece;
    game->to_move ^= 1;
}

enum checkers_end checkers_end(const struct checkers *game)
{
    static struct checkers_move moves[CHECKERS_MOVES_MAX];

    if (checkers_moves(game, moves) == 0)
        return game->to_move == 0 ? CHECKERS_SECOND_WON : CHECKERS_FIRST_WON;
    if (game->quiet >= CHECKERS_QUIET_DRAW)
        return CHECKERS_DRAW;
    return CHECKERS_PLAYING;
}

/* ---- The computer ---- */

static struct checkers_move pool[POOL_MOVES];
static int pool_used;
static long nodes, node_budget;
static bool (*hurry)(void);

/* For the player to move: material, men nearer the crown, a guarded back
 * row and the middle of the board */
static int piece_value(uint8_t piece, int square)
{
    int column, row, advance;

    if (piece & CHECKERS_KING)
        return 150;
    checkers_place(square, &column, &row);
    advance = checkers_side_of(piece) == 0 ? row : CHECKERS_SIDE - 1 - row;
    return 100 + 2 * advance + (advance == 0 ? 6 : 0)
         + (column >= 2 && column <= 5 ? 3 : 0);
}

static int evaluate(const struct checkers *game)
{
    int score = 0;

    for (int i = 0; i < CHECKERS_SQUARES; i++)
    {
        uint8_t piece = game->square[i];

        if (piece == 0)
            continue;
        if (checkers_side_of(piece) == game->to_move)
            score += piece_value(piece, i);
        else
            score -= piece_value(piece, i);
    }
    return score;
}

static int search(const struct checkers *game, int depth, int alpha, int beta,
                  int ply)
{
    struct checkers_move *moves = pool + pool_used;
    int count, best = -INFINITE;

    if (++nodes % 64 == 0 && hurry && hurry() && nodes >= HURRIED_NODES)
        node_budget = 0;
    if (game->quiet >= CHECKERS_QUIET_DRAW)
        return 0;
    count = generate(game, moves, POOL_MOVES - pool_used);
    if (count == 0)
        return -WIN_SCORE + ply;
    /* a forced jump is played out, so that an exchange isn't judged halfway */
    if (depth <= 0 && (!is_jump(moves[0].from, moves[0].to[0])
                       || ply >= PLY_MAX))
        return evaluate(game);
    pool_used += count;
    for (int i = 0; i < count && nodes < node_budget; i++)
    {
        struct checkers next = *game;
        int score;

        checkers_play(&next, &moves[i]);
        score = -search(&next, depth - 1, -beta, -alpha, ply + 1);
        if (score > best)
            best = score;
        if (best > alpha)
            alpha = best;
        if (alpha >= beta)
            break;
    }
    pool_used -= count;
    return best;
}

static uint32_t next_random(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

/* The best of the root's moves at one depth, a random one of those as good;
 * false if the budget ran out before every move was looked at */
static bool best_at(const struct checkers *game, struct checkers_move *moves,
                    int count, int depth, uint32_t *random, int *chosen)
{
    int best = -INFINITE, ties = 0;

    for (int i = 0; i < count; i++)
    {
        struct checkers next = *game;
        int score;

        checkers_play(&next, &moves[i]);
        /* a window just under the best: equal moves come back exact */
        score = -search(&next, depth - 1, -INFINITE, -(best - 1), 1);
        if (nodes >= node_budget)
            return false;
        if (score > best)
        {
            best = score;
            ties = 0;
        }
        if (score == best && next_random(random) % ++ties == 0)
            *chosen = i;
    }
    return true;
}

struct checkers_move checkers_think(const struct checkers *game, int depth,
                                    long budget, uint32_t random,
                                    bool (*stop)(void))
{
    struct checkers_move *moves = pool;
    int count = generate(game, moves, CHECKERS_MOVES_MAX);
    int chosen = 0;

    random |= 1;                /* xorshift never leaves 0 */
    nodes = 0;
    node_budget = budget;
    hurry = stop;
    pool_used = count;
    /* deeper each time, the last best first; a search cut short counts not */
    for (int d = 1; d <= depth && count > 1; d++)
    {
        int found = chosen;
        struct checkers_move first;

        if (!best_at(game, moves, count, d, &random, &found))
            break;
        first = moves[0];
        moves[0] = moves[found];
        moves[found] = first;
        chosen = 0;
    }
    pool_used = 0;
    return moves[chosen];
}
