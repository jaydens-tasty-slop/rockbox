/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "go_board.h"

void go_board_start(struct go_board *board, int columns, int rows)
{
    *board = (struct go_board) { .columns = columns, .rows = rows,
                                 .ko = GO_NOWHERE, .last = GO_NOWHERE };
}

/* The points beside one; returns how many */
static int neighbours(const struct go_board *board, int point, int *beside)
{
    int column = point % board->columns, row = point / board->columns;
    int count = 0;

    if (column > 0)
        beside[count++] = point - 1;
    if (column < board->columns - 1)
        beside[count++] = point + 1;
    if (row > 0)
        beside[count++] = point - board->columns;
    if (row < board->rows - 1)
        beside[count++] = point + board->columns;
    return count;
}

/* The stones connected to one, and how many free points they touch */
static struct { int16_t stones[GO_BOARD_POINTS]; int count, liberties; } group;

static void find_group(const struct go_board *board, int point)
{
    static uint8_t seen[GO_BOARD_POINTS];
    enum go_stone stone = board->point[point];
    int beside[4];

    for (int i = 0; i < GO_BOARD_POINTS; i++)
        seen[i] = 0;
    group.stones[0] = point;
    group.count = 1;
    group.liberties = 0;
    seen[point] = 1;
    for (int i = 0; i < group.count; i++)
        for (int j = neighbours(board, group.stones[i], beside) - 1; j >= 0; j--)
        {
            int next = beside[j];

            if (seen[next] || (board->point[next] != stone
                               && board->point[next] != GO_NONE))
                continue;
            seen[next] = 1;
            if (board->point[next] == GO_NONE)
                group.liberties++;
            else
                group.stones[group.count++] = next;
        }
}

/* Takes the group at a point off the board if it has no liberties. Returns
 * how many stones that were. */
static int take(struct go_board *board, int point)
{
    find_group(board, point);
    if (group.liberties > 0)
        return 0;
    for (int i = 0; i < group.count; i++)
        board->point[group.stones[i]] = GO_NONE;
    return group.count;
}

void go_board_pass(struct go_board *board)
{
    board->ko = board->last = GO_NOWHERE;
    board->last_taken = 0;
    board->note = GO_FINE;
}

void go_board_play(struct go_board *board, int point, enum go_stone stone)
{
    enum go_stone other = stone == GO_BLACK_STONE ? GO_WHITE_STONE
                                                  : GO_BLACK_STONE;
    int beside[4], last_taken = GO_NOWHERE, own;
    int count = neighbours(board, point, beside), old_ko = board->ko;
    bool was_free = board->point[point] == GO_NONE;

    go_board_pass(board);
    board->last = point;
    board->point[point] = stone;
    for (int i = 0; i < count; i++)
        if (board->point[beside[i]] == other)
        {
            int taken = take(board, beside[i]);

            board->last_taken += taken;
            if (taken)
                last_taken = beside[i];
        }
    board->taken[stone] += board->last_taken;
    own = take(board, point);
    board->taken[other] += own;
    if (!was_free)
        board->note = GO_ON_A_STONE;
    else if (own)
        board->note = GO_TAKES_ITSELF;
    else if (point == old_ko)
        board->note = GO_BREAKS_KO;
    /* a single stone that took one and could be taken back: a ko */
    if (own == 0 && board->last_taken == 1 && group.count == 1
        && group.liberties == 1)
        board->ko = last_taken;
}

void go_board_set(struct go_board *board, int point, enum go_stone stone)
{
    board->point[point] = stone;
    board->ko = GO_NOWHERE;
}

void go_board_name(int columns, int point, char *name)
{
    int column = point % columns, row = point / columns + 1;

    *name++ = "ABCDEFGHJKLMNOPQRST"[column];
    if (row >= 10)
        *name++ = '0' + row / 10;
    *name++ = '0' + row % 10;
    *name = '\0';
}
