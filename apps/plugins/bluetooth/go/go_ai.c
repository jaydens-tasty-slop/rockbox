/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The computer's go: see go_ai.h.
 *
 * The games are played on a board of its own with an edge around it, so a
 * neighbour is always one step away and never off the array. They know simple
 * ko only (go_check() already ruled out repeats for the first move), never
 * fill an eye of their own and end after two passes; then every point counts
 * for the colour that has it or alone touches it. The first move is chosen by
 * UCB1: the moves that win most get most of the games, and every move a few.
 */
#include <stddef.h>
#include "go_ai.h"

#define SIDE_MAX    (GO_AI_SIZE_MAX + 2)
#define CELLS_MAX   (SIDE_MAX * SIDE_MAX)
#define EDGE        3

/* The position thought about */
static int size, side, cells;
static enum go_color mover;
static int komi_halves;
static int opponent_passed;
static uint8_t root[CELLS_MAX];
static int16_t root_empty[CELLS_MAX], root_empty_count;

/* Its first moves, and what their games gave */
struct candidate {
    int16_t cell;
    uint32_t games, wins;
    uint32_t reward;        /* REWARD_MAX a game at most: see reward_of() */
};
static struct candidate candidates[GO_AI_SIZE_MAX * GO_AI_SIZE_MAX];
static int candidate_count;
static uint32_t games;
static uint32_t owned[3][CELLS_MAX];        /* games that ended with the point
                                             * Black's [GO_BLACK], White's [GO_WHITE] */

/* One game */
static uint8_t board[CELLS_MAX];
static int16_t empty[CELLS_MAX], empty_count;
static int16_t empty_at[CELLS_MAX];         /* a point's place in `empty` */
static uint16_t seen[CELLS_MAX], seen_mark;
static int16_t stack[CELLS_MAX];
static uint32_t random_state;

static uint32_t random_next(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static int cell_of(int point)
{
    return (point / size + 1) * side + point % size + 1;
}

static int point_of(int cell)
{
    return (cell / side - 1) * size + cell % side - 1;
}

/* ---- One game's board ---- */

static void empty_add(int cell)
{
    empty_at[cell] = empty_count;
    empty[empty_count++] = cell;
}

static void empty_remove(int cell)
{
    int at = empty_at[cell], moved = empty[--empty_count];

    empty[at] = moved;
    empty_at[moved] = at;
}

static void next_mark(void)
{
    if (++seen_mark == 0) {
        for (int i = 0; i < cells; i++)
            seen[i] = 0;
        seen_mark = 1;
    }
}

/* Does the group at `cell` have a liberty? */
static bool has_liberty(int cell)
{
    const int step[4] = { 1, -1, side, -side };
    uint8_t color = board[cell];
    int top = 0;

    next_mark();
    seen[cell] = seen_mark;
    stack[top++] = cell;
    while (top > 0) {
        int c = stack[--top];

        for (int i = 0; i < 4; i++) {
            int n = c + step[i];

            if (board[n] == GO_EMPTY)
                return true;
            if (board[n] == color && seen[n] != seen_mark) {
                seen[n] = seen_mark;
                stack[top++] = n;
            }
        }
    }
    return false;
}

/* The liberty of the group at `cell` if it has just one, else -1 */
static int last_liberty(int cell)
{
    const int step[4] = { 1, -1, side, -side };
    uint8_t color = board[cell];
    int top = 0, liberty = -1;

    next_mark();
    seen[cell] = seen_mark;
    stack[top++] = cell;
    while (top > 0) {
        int c = stack[--top];

        for (int i = 0; i < 4; i++) {
            int n = c + step[i];

            if (seen[n] == seen_mark)
                continue;
            if (board[n] == GO_EMPTY) {
                if (liberty >= 0)
                    return -1;
                liberty = n;
                seen[n] = seen_mark;
            }
            else if (board[n] == color) {
                seen[n] = seen_mark;
                stack[top++] = n;
            }
        }
    }
    return liberty;
}

/* Take the group at `cell` off; returns its stones */
static int take_group(int cell)
{
    const int step[4] = { 1, -1, side, -side };
    uint8_t color = board[cell];
    int top = 0, taken = 0;

    board[cell] = GO_EMPTY;
    stack[top++] = cell;
    while (top > 0) {
        int c = stack[--top];

        empty_add(c);
        taken++;
        for (int i = 0; i < 4; i++) {
            int n = c + step[i];

            if (board[n] == color) {
                board[n] = GO_EMPTY;
                stack[top++] = n;
            }
        }
    }
    return taken;
}

/* An eye of `color`'s: its stones on all four sides, and the diagonals not
 * the other's (one may be, away from the edge) */
static bool is_eye(const uint8_t *b, int cell, uint8_t color)
{
    const int step[4] = { 1, -1, side, -side };
    const int diagonal[4] = { side + 1, side - 1, -side + 1, -side - 1 };
    int other = 0, edge = 0;

    for (int i = 0; i < 4; i++)
        if (b[cell + step[i]] != color && b[cell + step[i]] != EDGE)
            return false;
    for (int i = 0; i < 4; i++) {
        uint8_t d = b[cell + diagonal[i]];

        if (d == EDGE)
            edge = 1;
        else if (d != GO_EMPTY && d != color)
            other++;
    }
    return other + edge < 2;
}

/* Play `color` at `cell` if it may; *ko is the point that may not be taken
 * back next, -1 for none */
static bool play(int cell, uint8_t color, int *ko)
{
    const int step[4] = { 1, -1, side, -side };
    uint8_t enemy = color == GO_BLACK ? GO_WHITE : GO_BLACK;
    int taken = 0, taken_at = -1;

    if (cell == *ko)
        return false;
    board[cell] = color;
    for (int i = 0; i < 4; i++) {
        int n = cell + step[i];

        if (board[n] == enemy && !has_liberty(n)) {
            int count = take_group(n);

            taken += count;
            taken_at = n;
        }
    }
    if (taken == 0 && !has_liberty(cell)) {
        board[cell] = GO_EMPTY;
        return false;
    }
    empty_remove(cell);
    *ko = -1;
    if (taken == 1) {
        int liberties = 0, friends = 0;

        for (int i = 0; i < 4; i++) {
            liberties += board[cell + step[i]] == GO_EMPTY;
            friends += board[cell + step[i]] == color;
        }
        if (liberties == 1 && friends == 0)
            *ko = taken_at;
    }
    return true;
}

/* Where `color` answers a move at `last` that left a group by it with one
 * liberty: take the other's, else run with its own; -1 for neither */
static int answer_atari(int last, uint8_t color)
{
    const int around[5] = { 0, 1, -1, side, -side };
    int run = -1;

    for (int i = 0; i < 5; i++) {
        int cell = last + around[i], liberty;

        if (board[cell] != GO_BLACK && board[cell] != GO_WHITE)
            continue;
        liberty = last_liberty(cell);
        if (liberty < 0)
            continue;
        if (board[cell] != color)
            return liberty;
        run = liberty;
    }
    return run;
}

/* To the end from `board`, `color` to move after a move at `last` (-1: a
 * pass); returns Black's lead in halves. A group by the last move left with
 * one liberty is taken or runs; the rest is chance. */
static int playout(uint8_t color, int ko, int last)
{
    const int step[4] = { 1, -1, side, -side };
    int passes = 0, limit = 3 * size * size, black = 0, white = 0;

    while (passes < 2 && limit-- > 0) {
        int left = empty_count, liberty;
        bool moved = false;

        if (last >= 0 && (liberty = answer_atari(last, color)) >= 0
            && play(liberty, color, &ko)) {
            moved = true;
            left = 0;
            last = liberty;
        }
        while (left > 0) {
            int i = random_next() % left, cell = empty[i];

            if (!is_eye(board, cell, color) && play(cell, color, &ko)) {
                moved = true;
                last = cell;
                break;
            }
            /* not this one again this turn: behind the ones left to try */
            empty[i] = empty[left - 1];
            empty_at[empty[i]] = i;
            empty[left - 1] = cell;
            empty_at[cell] = left - 1;
            left--;
        }
        passes = moved ? 0 : passes + 1;
        if (!moved)
            ko = last = -1;
        color = color == GO_BLACK ? GO_WHITE : GO_BLACK;
    }
    for (int cell = side; cell < cells - side; cell++) {
        uint8_t owner = board[cell];

        if (owner == EDGE)
            continue;
        if (owner == GO_EMPTY) {
            for (int i = 0; i < 4; i++) {
                uint8_t n = board[cell + step[i]];

                if (n == GO_EMPTY || n == EDGE)
                    continue;
                if (owner == GO_EMPTY)
                    owner = n;
                else if (owner != n) {
                    owner = GO_EMPTY;
                    break;
                }
            }
        }
        black += owner == GO_BLACK;
        white += owner == GO_WHITE;
        owned[owner][cell]++;
    }
    return 2 * (black - white) - komi_halves;
}

/* ---- Choosing ---- */

/* A game's worth to the mover: mostly whether it won, a little by how much,
 * so that among moves that all win (or all lose) the bigger lead counts */
#define REWARD_MAX 16

static uint32_t reward_of(int lead_halves)
{
    int points = lead_halves / 2;

    if (points > 20)
        points = 20;
    if (points < -20)
        points = -20;
    return (lead_halves > 0 ? 12 : 0) + (uint32_t)(points + 20) / 10;
}

static uint32_t square_root(uint32_t n)
{
    uint32_t root_ = 0, bit = 1u << 30;

    while (bit > n)
        bit >>= 2;
    while (bit) {
        if (n >= root_ + bit) {
            n -= root_ + bit;
            root_ = (root_ >> 1) + bit;
        }
        else
            root_ >>= 1;
        bit >>= 2;
    }
    return root_;
}

static int log2_of(uint32_t n)
{
    int l = 0;

    while (n >>= 1)
        l++;
    return l;
}

/* UCB1 in fixed point: the win rate in 1/4096, and an exploration term that
 * shrinks as a move's games grow */
static struct candidate *pick(void)
{
    struct candidate *best = &candidates[0];
    uint32_t best_value = 0;
    uint32_t ln = (uint32_t)(log2_of(games + 1) + 1) * 2839;  /* *ln 2 * 4096 */

    for (int i = 0; i < candidate_count; i++) {
        struct candidate *c = &candidates[i];
        uint32_t value;

        if (c->games == 0)
            return c;
        value = c->reward * (4096 / REWARD_MAX) / c->games
              + square_root(ln * 4096 / c->games) * 3 / 4;
        if (value > best_value) {
            best_value = value;
            best = c;
        }
    }
    return best;
}

bool go_ai_begin(const struct go *game, int komi, uint32_t seed)
{
    if (game->size > GO_AI_SIZE_MAX)
        return false;
    size = game->size;
    side = size + 2;
    cells = side * side;
    mover = game->to_move;
    komi_halves = komi;
    opponent_passed = game->passes > 0;
    random_state = seed ? seed : 0x9E3779B9u;
    games = 0;
    candidate_count = 0;
    root_empty_count = 0;
    for (int cell = 0; cell < cells; cell++) {
        root[cell] = EDGE;
        owned[GO_BLACK][cell] = owned[GO_WHITE][cell] = 0;
    }
    for (int point = 0; point < size * size; point++)
        root[cell_of(point)] = game->point[point];
    for (int point = 0; point < size * size; point++) {
        int cell = cell_of(point);

        if (root[cell] != GO_EMPTY)
            continue;
        root_empty[root_empty_count++] = cell;
        if (!is_eye(root, cell, mover) && go_check(game, point) == GO_LEGAL) {
            candidates[candidate_count].cell = cell;
            candidates[candidate_count].games = 0;
            candidates[candidate_count].wins = 0;
            candidates[candidate_count].reward = 0;
            candidate_count++;
        }
    }
    return true;
}

int go_ai_think(int count)
{
    uint8_t other = mover == GO_BLACK ? GO_WHITE : GO_BLACK;

    while (count-- > 0) {
        /* no move to try (a finished game): games from the position itself,
         * for go_ai_dead() */
        struct candidate *c = candidate_count > 0 ? pick() : NULL;
        int ko = -1, lead;

        for (int i = 0; i < cells; i++)
            board[i] = root[i];
        empty_count = 0;
        for (int i = 0; i < root_empty_count; i++)
            empty_add(root_empty[i]);
        if (!c)
            lead = playout(mover, ko, -1);
        else if (play(c->cell, mover, &ko))
            lead = playout(other, ko, c->cell);
        else {
            /* go_check() allowed it, so this does not happen; stay safe */
            c->games++;
            games++;
            continue;
        }
        games++;
        if (!c)
            continue;
        if (mover == GO_WHITE)
            lead = -lead;
        c->games++;
        c->wins += lead > 0;
        c->reward += reward_of(lead);
    }
    return games;
}

static struct candidate *most_played(void)
{
    struct candidate *best = NULL;

    for (int i = 0; i < candidate_count; i++)
        if (!best || candidates[i].games > best->games)
            best = &candidates[i];
    return best;
}

int go_ai_win_percent(void)
{
    struct candidate *best = most_played();

    return best && best->games ? (int)(best->wins * 100 / best->games) : 0;
}

/* The points the games mostly left to each, komi counted, as the mover's
 * lead in halves. A point neither has in most games counts for nobody. */
static int estimated_lead(void)
{
    int lead = -komi_halves;

    for (int point = 0; point < size * size; point++) {
        int cell = cell_of(point);

        if (owned[GO_BLACK][cell] * 2 > games)
            lead += 2;
        else if (owned[GO_WHITE][cell] * 2 > games)
            lead -= 2;
    }
    return mover == GO_BLACK ? lead : -lead;
}

int go_ai_choice(void)
{
    struct candidate *best = most_played();

    if (!best || best->games == 0)
        return GO_PASS;
    /* the other player passed: end it when ahead, or when it is lost */
    if (opponent_passed && games > 0
        && (estimated_lead() > 0 || go_ai_win_percent() < 15))
        return GO_PASS;
    return point_of(best->cell);
}

void go_ai_dead(uint8_t *dead)
{
    for (int point = 0; point < size * size; point++) {
        int cell = cell_of(point);
        int other = root[cell] == GO_BLACK ? GO_WHITE : GO_BLACK;

        dead[point] = root[cell] != GO_EMPTY && games > 0
                      && owned[other][cell] * 2 > games;
    }
}
