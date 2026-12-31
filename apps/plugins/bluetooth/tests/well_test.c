/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tests of blockduel/well.c and its computer player */
#include <stdio.h>
#include <string.h>
#include "../blockduel/well.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED well_test.c:%d: %s\n", __LINE__, #what); return -1; } } while (0)

static struct well well, other;

static void fill(int y, int gap)
{
    memset(well.squares[y], 0, WELL_WIDTH);
    if (gap >= 0)
        well.squares[y][gap] = WELL_EMPTY;
}

static int lines_and_rubble(void)
{
    struct landing landing;
    uint8_t bits[WELL_PACKED];

    well_start(&well, 5);
    for (int y = 16; y < 20; y++)
        fill(y, 4);
    well.squares[15][0] = 3;                    /* falls down by four */
    well.piece = (struct piece) { .figure = 1, .turn = 1, .x = 4, .y = 2 };
    well_threaten(&well, 3);
    well.piece = well_resting(&well);
    landing = well_land(&well);
    CHECK(landing.cleared == 4 && landing.attack == 1 && well.threat == 0);
    CHECK(well.squares[19][0] == 3 && well.squares[19][1] == WELL_EMPTY);

    well_threaten(&well, 2);
    well.piece = well_resting(&well);
    landing = well_land(&well);
    CHECK(landing.cleared == 0 && well.threat == 0 && !well.full);
    CHECK(well.squares[17][0] == 3);            /* lifted by two */
    int gaps = 0;
    for (int x = 0; x < WELL_WIDTH; x++)
        gaps += well.squares[19][x] == WELL_EMPTY;
    CHECK(gaps == 1);
    well_pack(&well, bits);
    for (int i = 0; i < WELL_WIDTH * WELL_HEIGHT; i++)
        CHECK(well_packed_square(bits, i % WELL_WIDTH, i / WELL_WIDTH)
              == (well.squares[i / WELL_WIDTH][i % WELL_WIDTH] != WELL_EMPTY));
    return 0;
}

static int turning(void)
{
    well_start(&well, 1);
    well.piece = (struct piece) { .figure = 1, .turn = 1, .x = 0, .y = 5 };
    CHECK(well_fits(&well, &well.piece));
    CHECK(well_turn(&well));                    /* pushed off the wall */
    CHECK(!well_move(&well, -5, 0));
    return 0;
}

/* The same seed gives the same pieces, whatever happens in between */
static int same_pieces(void)
{
    well_start(&well, 77);
    well_start(&other, 77);
    for (int i = 0; i < 12; i++)
    {
        CHECK(well.piece.figure == other.piece.figure);
        if (i % 3 == 0)
            well_threaten(&well, 1);
        well.piece = well_best_place(&well);
        well.piece = well_resting(&well);
        well_land(&well);
        other.piece = well_resting(&other);
        well_land(&other);
        memset(other.squares, WELL_EMPTY, sizeof(other.squares));
        other.full = false;
    }
    return 0;
}

/* Pieces until the computer has lost, with rubble after every `calm` pieces */
static int computer_lasts(int seed, int calm)
{
    int pieces = 0;

    well_start(&well, seed);
    while (!well.full && pieces < 100000)
    {
        if (++pieces % calm == 0)
            well_threaten(&well, 1);
        well.piece = well_best_place(&well);
        CHECK(well_fits(&well, &well.piece));
        well.piece = well_resting(&well);
        well_land(&well);
    }
    return pieces;
}

static int computer(void)
{
    int alone = 0, attacked = 0;

    for (int seed = 0; seed < 50; seed++)
    {
        int lasted = computer_lasts(seed, 1000000);
        CHECK(lasted > 30);
        alone += lasted;
        attacked += computer_lasts(seed, 5);
    }
    printf("ok     blocks: the computer lasts %d pieces, %d with rubble\n",
           alone / 50, attacked / 50);
    CHECK(alone / 50 > 300 && attacked < alone);
    return 0;
}

int main(void)
{
    return lines_and_rubble() < 0 || turning() < 0 || same_pieces() < 0
        || computer() < 0;
}
