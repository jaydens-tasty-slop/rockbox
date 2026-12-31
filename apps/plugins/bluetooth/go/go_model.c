/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "go_model.h"

/* Scratch for one search through a group or a region at a time */
static uint8_t seen[GO_POINTS_MAX];
static uint16_t found[GO_POINTS_MAX];
static uint8_t scratch[GO_POINTS_MAX];

enum go_color go_other(enum go_color color)
{
    return color == GO_BLACK ? GO_WHITE : GO_BLACK;
}

/* A stone's part of the position's hash: the same numbers on every player */
static uint32_t key(int point, enum go_color color)
{
    uint32_t x = (uint32_t)point * 2 + color + 0x9E3779B9u;

    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static void remember(struct go *game)
{
    if (game->history_count == GO_HISTORY_MAX)
    {
        for (int i = 1; i < GO_HISTORY_MAX; i++)
            game->history[i - 1] = game->history[i];
        game->history_count--;
    }
    game->history[game->history_count++] = game->hash;
}

void go_start(struct go *game, int size)
{
    game->size = size < 2 ? 2 : size > GO_SIZE_MAX ? GO_SIZE_MAX : size;
    for (int i = 0; i < GO_POINTS_MAX; i++)
    {
        game->point[i] = GO_EMPTY;
        game->dead[i] = 0;
    }
    game->to_move = GO_BLACK;
    game->passes = 0;
    game->last = GO_PASS;
    game->moves = 0;
    game->handicap = 0;
    game->captured[GO_BLACK] = game->captured[GO_WHITE] = 0;
    game->marking = false;
    game->hash = 0;
    game->history_count = 0;
    remember(game);
}

int go_handicap_points(int size, int stones, int *points)
{
    int edge = size >= 13 ? 3 : 2, lo = edge, hi = size - 1 - edge;
    int mid = size / 2, count = 0;
    /* D4 Q16 D16 Q4 D10 Q10 K4 K16 on 19 x 19, then K10 for an odd count */
    const int at[8][2] = { { lo, lo }, { hi, hi }, { lo, hi }, { hi, lo },
                           { lo, mid }, { hi, mid }, { mid, lo }, { mid, hi } };
    int sides;

    if (size < 7 || !(size & 1) || stones < 2 || stones > GO_HANDICAP_MAX)
        return 0;
    sides = stones >= 5 && (stones & 1) ? stones - 1 : stones;
    for (int i = 0; i < sides; i++)
        points[count++] = at[i][0] + at[i][1] * size;
    if (sides < stones)
        points[count++] = mid + mid * size;
    return count;
}

void go_handicap(struct go *game, int stones)
{
    int points[GO_HANDICAP_MAX];
    int count = game->moves ? 0
              : go_handicap_points(game->size, stones, points);

    if (!count)
        return;
    for (int i = 0; i < count; i++)
    {
        game->point[points[i]] = GO_BLACK;
        game->hash ^= key(points[i], GO_BLACK);
    }
    game->handicap = count;
    game->to_move = GO_WHITE;
    game->history_count = 0;
    remember(game);
}

bool go_valid(const struct go *game)
{
    int points = game->size * game->size;
    uint32_t hash = 0;

    if (game->size < 2 || game->size > GO_SIZE_MAX
        || (game->to_move != GO_BLACK && game->to_move != GO_WHITE)
        || game->passes < 0 || game->passes > 2
        || game->marking != (game->passes == 2)
        || game->moves < 0 || game->handicap < 0
        || game->handicap > GO_HANDICAP_MAX
        || (game->last != GO_PASS && (game->last < 0 || game->last >= points))
        || game->captured[GO_BLACK] < 0 || game->captured[GO_WHITE] < 0
        || game->history_count < 1 || game->history_count > GO_HISTORY_MAX)
        return false;
    for (int i = 0; i < GO_POINTS_MAX; i++)
    {
        if (game->point[i] > GO_WHITE || game->dead[i] > 1
            || (i >= points && (game->point[i] || game->dead[i])))
            return false;
        if (game->point[i])
            hash ^= key(i, game->point[i]);
    }
    for (int i = 0; i < game->moves && i < GO_MOVES_MAX; i++)
        if (game->list[i] != GO_PASS
            && (game->list[i] < 0 || game->list[i] >= points))
            return false;
    return hash == game->hash
        && game->history[game->history_count - 1] == hash;
}

static int neighbours(int size, int point, int *next)
{
    int column = point % size, row = point / size, count = 0;

    if (column > 0)
        next[count++] = point - 1;
    if (column < size - 1)
        next[count++] = point + 1;
    if (row > 0)
        next[count++] = point - size;
    if (row < size - 1)
        next[count++] = point + size;
    return count;
}

/* The points joined to `point` through points that `joins` accepts, into
 * found[]; returns how many. `touches` gets a bit (1 << color) for each
 * colour seen just outside. */
static int flood(const uint8_t *board, int size, int point,
                 bool (*joins)(const uint8_t *board, int at, int from),
                 unsigned *touches)
{
    int count = 0;

    for (int i = 0; i < size * size; i++)
        seen[i] = 0;
    found[count++] = point;
    seen[point] = 1;
    *touches = 0;
    for (int i = 0; i < count; i++)
    {
        int next[4], n = neighbours(size, found[i], next);

        for (int j = 0; j < n; j++)
        {
            if (seen[next[j]])
                continue;
            if (joins(board, next[j], point))
            {
                seen[next[j]] = 1;
                found[count++] = next[j];
            }
            else
                *touches |= 1u << board[next[j]];
        }
    }
    return count;
}

static bool same_stones(const uint8_t *board, int at, int from)
{
    return board[at] == board[from];
}

/* Places a stone on `board` and takes what it leaves without liberties;
 * returns the stones taken, or -1 if its own group then has none */
static int place_stone(uint8_t *board, int size, int point,
                       enum go_color color, uint32_t *hash)
{
    int next[4], n = neighbours(size, point, next), taken = 0;
    unsigned touches;

    board[point] = color;
    *hash ^= key(point, color);
    for (int j = 0; j < n; j++)
    {
        int count;

        if (board[next[j]] != go_other(color))
            continue;
        count = flood(board, size, next[j], same_stones, &touches);
        if (touches & 1u << GO_EMPTY)
            continue;
        for (int i = 0; i < count; i++)
        {
            board[found[i]] = GO_EMPTY;
            *hash ^= key(found[i], go_other(color));
        }
        taken += count;
    }
    flood(board, size, point, same_stones, &touches);
    return touches & 1u << GO_EMPTY ? taken : -1;
}

enum go_legality go_check(const struct go *game, int point)
{
    uint32_t hash = game->hash;

    if (point < 0 || point >= game->size * game->size)
        return GO_OFF_BOARD;
    if (game->point[point] != GO_EMPTY)
        return GO_OCCUPIED;
    for (int i = 0; i < game->size * game->size; i++)
        scratch[i] = game->point[i];
    if (place_stone(scratch, game->size, point, game->to_move, &hash) < 0)
        return GO_SUICIDE;
    for (int i = 0; i < game->history_count; i++)
        if (game->history[i] == hash)
            return GO_REPEATS;
    return GO_LEGAL;
}

void go_play(struct go *game, int point)
{
    int taken = place_stone(game->point, game->size, point, game->to_move,
                            &game->hash);

    game->captured[game->to_move] += taken > 0 ? taken : 0;
    remember(game);
    game->to_move = go_other(game->to_move);
    game->passes = 0;
    game->last = point;
    if (game->moves < GO_MOVES_MAX)
        game->list[game->moves] = point;
    game->moves++;
}

void go_pass(struct go *game)
{
    game->to_move = go_other(game->to_move);
    game->last = GO_PASS;
    if (game->moves < GO_MOVES_MAX)
        game->list[game->moves] = GO_PASS;
    game->moves++;
    if (++game->passes >= 2)
        game->marking = true;
}

void go_toggle_dead(struct go *game, int point)
{
    unsigned touches;
    int count;
    uint8_t dead;

    if (point < 0 || point >= game->size * game->size
        || game->point[point] == GO_EMPTY)
        return;
    count = flood(game->point, game->size, point, same_stones, &touches);
    dead = !game->dead[point];
    for (int i = 0; i < count; i++)
        game->dead[found[i]] = dead;
}

void go_resume(struct go *game)
{
    for (int i = 0; i < GO_POINTS_MAX; i++)
        game->dead[i] = 0;
    game->marking = false;
    game->passes = 0;
}

/* Living stones: the rest is empty for the count */
static bool empty_or_dead(const uint8_t *board, int at, int from)
{
    (void)from;
    return board[at] == GO_EMPTY;
}

void go_score(const struct go *game, int *black, int *white, uint8_t *owner)
{
    int points = game->size * game->size;
    unsigned touches;

    *black = *white = 0;
    for (int i = 0; i < points; i++)
        scratch[i] = game->dead[i] ? GO_EMPTY : game->point[i];
    for (int i = 0; i < points; i++)
        if (owner)
            owner[i] = scratch[i];
    for (int i = 0; i < points; i++)
    {
        if (scratch[i] == GO_BLACK)
            ++*black;
        else if (scratch[i] == GO_WHITE)
            ++*white;
    }
    /* each region of empty points once: its points become 3 when counted */
    for (int i = 0; i < points; i++)
    {
        int count;
        enum go_color region = GO_EMPTY;

        if (scratch[i] != GO_EMPTY)
            continue;
        count = flood(scratch, game->size, i, empty_or_dead, &touches);
        if (touches == 1u << GO_BLACK)
            region = GO_BLACK;
        else if (touches == 1u << GO_WHITE)
            region = GO_WHITE;
        for (int j = 0; j < count; j++)
        {
            scratch[found[j]] = 3;
            if (owner)
                owner[found[j]] = region;
        }
        if (region == GO_BLACK)
            *black += count;
        else if (region == GO_WHITE)
            *white += count;
    }
}
