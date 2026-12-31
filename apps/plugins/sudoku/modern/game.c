/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "game.h"
#include "../generator.h"

#define MAX_CHANGES 512                 /* cells changed, to undo */

struct sudoku_state_t game;

/* A cell before a change; after undoing it, from after the change */
static struct change {
    unsigned char cell;
    char number;
    short marks;
    bool goes_on;                       /* one move with the change before */
} changes[MAX_CHANGES];

static int change_count, undone;        /* the last `undone` are undone */
static bool in_move;                    /* changes belong together */

static const char default_game[CELLS + 1] =
    "010307004" "000060102" "000080560"
    "060000029" "000503000" "790000030"
    "085030000" "102070000" "000408050";

/* ---- the board ---- */

static char *number_at(int cell)
{
    return &game.currentboard[cell / SIDE][cell % SIDE];
}

static char *given_at(int cell)
{
    return &game.startboard[cell / SIDE][cell % SIDE];
}

static short *marks_at(int cell)
{
    return &game.possiblevals[cell / SIDE][cell % SIDE];
}

int game_number(int cell)
{
    return *number_at(cell) - '0';
}

int game_marks(int cell)
{
    return *marks_at(cell);
}

bool game_is_given(int cell)
{
    return *given_at(cell) != '0';
}

static int box_of(int cell)
{
    return cell / SIDE / 3 * 3 + cell % SIDE / 3;
}

bool game_cells_meet(int a, int b)
{
    return a / SIDE == b / SIDE || a % SIDE == b % SIDE ||
           box_of(a) == box_of(b);
}

static bool number_meets_same(int cell, int number)
{
    for (int other = 0; other < CELLS; other++)
        if (other != cell && game_number(other) == number &&
            game_cells_meet(cell, other))
            return true;
    return false;
}

bool game_is_in_conflict(int cell)
{
    return game_number(cell) && number_meets_same(cell, game_number(cell));
}

int game_count_of(int number)
{
    int count = 0;

    for (int cell = 0; cell < CELLS; cell++)
        count += game_number(cell) == number;
    return count;
}

bool game_is_solved(void)
{
    for (int cell = 0; cell < CELLS; cell++)
        if (!game_number(cell) || game_is_in_conflict(cell))
            return false;
    return true;
}

bool game_givens_conflict(void)
{
    for (int cell = 0; cell < CELLS; cell++)
        for (int other = 0; other < cell; other++)
            if (game_is_given(cell) && *given_at(cell) == *given_at(other) &&
                game_cells_meet(cell, other))
                return true;
    return false;
}

/* ---- undoing ---- */

static void swap_with_board(struct change *change)
{
    struct change before = *change;

    change->number = *number_at(change->cell);
    change->marks = *marks_at(change->cell);
    *number_at(change->cell) = before.number;
    *marks_at(change->cell) = before.marks;
    if (game.editmode)
        *given_at(change->cell) = before.number;
}

static void change_cell(int cell, int number, int marks)
{
    if (game_number(cell) == number && *marks_at(cell) == marks)
        return;
    change_count -= undone;
    undone = 0;
    if (change_count == MAX_CHANGES) {
        /* the oldest half; the rest may start within a move */
        change_count -= MAX_CHANGES / 2;
        memmove(changes, changes + MAX_CHANGES / 2,
                change_count * sizeof(changes[0]));
        changes[0].goes_on = false;
    }
    changes[change_count] = (struct change){ cell, number + '0', marks,
                                             in_move };
    swap_with_board(&changes[change_count++]);
    in_move = true;
}

bool game_can_undo(void)
{
    return undone < change_count;
}

bool game_can_redo(void)
{
    return undone > 0;
}

int game_undo(void)
{
    struct change *change;

    do {
        change = &changes[change_count - ++undone];
        swap_with_board(change);
    } while (change->goes_on);
    return change->cell;
}

int game_redo(void)
{
    int first = change_count - undone;

    do
        swap_with_board(&changes[change_count - undone--]);
    while (undone && changes[change_count - undone].goes_on);
    return changes[first].cell;
}

void game_forget_moves(void)
{
    change_count = undone = 0;
}

/* ---- moves ---- */

static bool may_change(int cell)
{
    in_move = false;
    return game.editmode || !game_is_given(cell);
}

void game_enter(int cell, int number, bool tidy_marks)
{
    if (!may_change(cell))
        return;
    if (number == game_number(cell))
        number = 0;
    change_cell(cell, number, *marks_at(cell));
    if (!number || !tidy_marks)
        return;
    for (int other = 0; other < CELLS; other++)
        if (game_cells_meet(cell, other))
            change_cell(other, game_number(other),
                        *marks_at(other) & ~(1 << number));
}

void game_toggle_mark(int cell, int number)
{
    if (may_change(cell) && !game_number(cell) && !game.editmode)
        change_cell(cell, 0, *marks_at(cell) ^ (1 << number));
}

/* The number first, and the marks beneath it when erased again */
void game_erase(int cell)
{
    if (may_change(cell))
        change_cell(cell, 0, game_number(cell) ? *marks_at(cell) : 0);
}

static int possible_numbers(int cell)
{
    int marks = 0;

    for (int number = 1; number <= SIDE; number++)
        if (!number_meets_same(cell, number))
            marks |= 1 << number;
    return marks;
}

void game_fill_marks(void)
{
    in_move = false;
    for (int cell = 0; cell < CELLS; cell++)
        if (!game_number(cell))
            change_cell(cell, 0, possible_numbers(cell));
}

bool game_solve(void)
{
    static struct sudoku_state_t solution;

    in_move = false;
    solution = game;
    if (!sudoku_solve_board(&solution))
        return false;
    for (int cell = 0; cell < CELLS; cell++)
        change_cell(cell,
                    solution.currentboard[cell / SIDE][cell % SIDE] - '0',
                    *marks_at(cell));
    return true;
}

void game_start_again(void)
{
    in_move = false;
    for (int cell = 0; cell < CELLS; cell++)
        if (!game_is_given(cell))
            change_cell(cell, 0, 0);
}

/* ---- boards ---- */

void game_clear(void)
{
    memset(&game, 0, sizeof(game));
    memset(game.startboard, '0', sizeof(game.startboard));
    memset(game.currentboard, '0', sizeof(game.currentboard));
    rb->strlcpy(game.filename, GAME_FILE, sizeof(game.filename));
    game_forget_moves();
}

void game_load_default(void)
{
    game_clear();
    memcpy(game.startboard, default_game, CELLS);
    memcpy(game.currentboard, default_game, CELLS);
    game_keep_copy();
}

void game_keep_copy(void)
{
    memcpy(game.savedboard, game.currentboard, sizeof(game.savedboard));
    memcpy(game.savedpossible, game.possiblevals, sizeof(game.savedpossible));
}

void game_restore_copy(void)
{
    in_move = false;
    for (int cell = 0; cell < CELLS; cell++)
        change_cell(cell, game.savedboard[cell / SIDE][cell % SIDE] - '0',
                    game.savedpossible[cell / SIDE][cell % SIDE]);
}
