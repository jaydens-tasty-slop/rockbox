/***************************************************************************
 * The rules are from apps/plugins/rockblox.c:
 * Copyright (C) 2005 Eli Sherer
 * Heavily modified for embedded use by Björn Stenberg (bjorn@haxx.se)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#ifdef MP_NATIVE_TEST
#include <string.h>
#else
#include "plugin.h"
#define memmove rb->memmove
#define memset rb->memset
#endif
#include "well.h"

#define THREAT_MAX  8           /* rows that rise at once, at most */

static const struct
{
    int turns;
    signed char x[FIGURE_BLOCKS], y[FIGURE_BLOCKS];
} figures[FIGURES] = {
    { 1, { -1, 0, -1, 0 },  { 0, 0, 1, 1 } },   /* O */
    { 2, { -2, -1, 0, 1 },  { 0, 0, 0, 0 } },   /* I */
    { 2, { 0, 1, -1, 0 },   { 0, 0, 1, 1 } },   /* Z */
    { 2, { -1, 0, 0, 1 },   { 0, 0, 1, 1 } },   /* S */
    { 4, { -1, 0, 1, 1 },   { 0, 0, 0, 1 } },   /* L */
    { 4, { -1, 0, 1, -1 },  { 0, 0, 0, 1 } },   /* J */
    { 4, { -1, 0, 1, 0 },   { 0, 0, 0, 1 } },   /* T */
};

/* Lines for the other side, by lines cleared at once */
static const uint8_t attacks[FIGURE_BLOCKS + 1] = { 0, 0, 1, 2, 4 };

int figure_turns(int figure) { return figures[figure].turns; }

void piece_square(const struct piece *piece, int i, int *x, int *y)
{
    int across = figures[piece->figure].x[i], down = figures[piece->figure].y[i];

    for (int turn = 0; turn < piece->turn; turn++)
    {
        int was_across = across;
        across = down;
        down = -was_across;
    }
    *x = piece->x + across;
    *y = piece->y + down;
}

bool well_fits(const struct well *well, const struct piece *piece)
{
    for (int i = 0; i < FIGURE_BLOCKS; i++)
    {
        int x, y;
        piece_square(piece, i, &x, &y);
        if (x < 0 || x >= WELL_WIDTH || y < 0 || y >= WELL_HEIGHT
            || well->squares[y][x] != WELL_EMPTY)
            return false;
    }
    return true;
}

/* ---- Pieces ---- */

static int random_below(struct well *well, int limit)
{
    well->random = well->random * 1664525u + 1013904223u;
    return (well->random >> 16) % limit;
}

static void next_piece(struct well *well)
{
    well->piece = (struct piece) { .figure = well->next, .x = WELL_WIDTH / 2,
                                   .y = 1 };
    well->next = random_below(well, FIGURES);
    well->full = !well_fits(well, &well->piece);
}

void well_start(struct well *well, uint32_t seed)
{
    memset(well, 0, sizeof(*well));
    memset(well->squares, WELL_EMPTY, sizeof(well->squares));
    well->random = seed;
    well->next = random_below(well, FIGURES);
    next_piece(well);
}

static bool move_to(struct well *well, struct piece piece)
{
    if (well->full || !well_fits(well, &piece))
        return false;
    well->piece = piece;
    return true;
}

bool well_move(struct well *well, int across, int down)
{
    struct piece piece = well->piece;

    piece.x += across;
    piece.y += down;
    return move_to(well, piece);
}

/* Beside a wall or a block it moves over by up to two */
bool well_turn(struct well *well)
{
    static const signed char shifts[] = { 0, 1, -1, 2, -2 };
    struct piece piece = well->piece;

    piece.turn = (piece.turn + 1) % figures[piece.figure].turns;
    for (unsigned i = 0; i < sizeof(shifts); i++)
    {
        piece.x = well->piece.x + shifts[i];
        if (move_to(well, piece))
            return true;
    }
    return false;
}

struct piece well_resting(const struct well *well)
{
    struct piece piece = well->piece;

    do
        piece.y++;
    while (well_fits(well, &piece));
    piece.y--;
    return piece;
}

/* ---- Lines ---- */

static bool line_is_full(const struct well *well, int y)
{
    for (int x = 0; x < WELL_WIDTH; x++)
        if (well->squares[y][x] == WELL_EMPTY)
            return false;
    return true;
}

static int clear_lines(struct well *well)
{
    int cleared = 0;

    for (int y = 0; y < WELL_HEIGHT; y++)
    {
        if (!line_is_full(well, y))
            continue;
        memmove(well->squares[1], well->squares[0], y * WELL_WIDTH);
        memset(well->squares[0], WELL_EMPTY, WELL_WIDTH);
        cleared++;
    }
    return cleared;
}

/* Rows with one gap, in the same column as they come together. The gap is by
 * its own chance, so that both sides keep the same pieces. */
static void raise_rubble(struct well *well)
{
    int rows = well->threat, kept = WELL_HEIGHT - rows;
    int gap = (well->lines * 7 + well->piece.x * 3 + well->threat) % WELL_WIDTH;

    for (int y = 0; y < rows; y++)
        for (int x = 0; x < WELL_WIDTH; x++)
            if (well->squares[y][x] != WELL_EMPTY)
                well->full = true;          /* pushed out at the top */
    memmove(well->squares[0], well->squares[rows], kept * WELL_WIDTH);
    memset(well->squares[kept], WELL_RUBBLE, rows * WELL_WIDTH);
    for (int y = kept; y < WELL_HEIGHT; y++)
        well->squares[y][gap] = WELL_EMPTY;
    well->threat = 0;
}

struct landing well_land(struct well *well)
{
    struct landing landing;
    int parried;

    for (int i = 0; i < FIGURE_BLOCKS; i++)
    {
        int x, y;
        piece_square(&well->piece, i, &x, &y);
        well->squares[y][x] = well->piece.figure;
    }
    landing.cleared = clear_lines(well);
    landing.attack = attacks[landing.cleared];
    well->lines += landing.cleared;

    /* an attack first takes away what threatens */
    parried = landing.attack < well->threat ? landing.attack : well->threat;
    landing.attack -= parried;
    well->threat -= parried;
    if (landing.cleared == 0 && well->threat > 0)
        raise_rubble(well);
    if (!well->full)
        next_piece(well);
    return landing;
}

void well_threaten(struct well *well, int lines)
{
    well->threat += lines < 0 ? 0 : lines;
    if (well->threat > THREAT_MAX)
        well->threat = THREAT_MAX;
}

/* ---- The small picture ---- */

void well_pack(const struct well *well, uint8_t *bits)
{
    memset(bits, 0, WELL_PACKED);
    for (int i = 0; i < WELL_WIDTH * WELL_HEIGHT; i++)
        if (well->squares[i / WELL_WIDTH][i % WELL_WIDTH] != WELL_EMPTY)
            bits[i / 8] |= 1 << (i % 8);
}

bool well_packed_square(const uint8_t *bits, int x, int y)
{
    int i = y * WELL_WIDTH + x;

    return bits[i / 8] >> (i % 8) & 1;
}
