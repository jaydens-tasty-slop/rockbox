/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tests of ribbons/field.c: two players, each with their own field, whose
 * turns reach the other some steps late */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../ribbons/field.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED field_test.c:%d: %s\n", __LINE__, #what); return -1; } } while (0)

#define LATE_MAX 8

struct player
{
    struct field field, turned;         /* `turned`: for the computer, which
                                         * plays THEIRS */
    struct turn sent[4000];
    int sent_count, taken;              /* `taken`: of the other's */
    bool crashed;
};
static struct player players[2];

/* The computer decides for the side THEIRS: show it this field so */
static enum direction way(struct player *player)
{
    struct field *turned = &player->turned;

    *turned = player->field;
    turned->last[MINE] = player->field.last[THEIRS];
    turned->last[THEIRS] = player->field.last[MINE];
    return field_computers_way(turned, rand);
}

static int take_turns(struct player *player, const struct player *other,
                      int late)
{
    while (player->taken < other->sent_count
           && other->sent[player->taken].step <= player->field.step - late)
        CHECK(field_take_turn(&player->field, other->sent[player->taken++]));
    return 0;
}

static int step(struct player *player, const struct player *other, int late)
{
    if (field_turn(&player->field, MINE, way(player)))
        player->sent[player->sent_count++] = player->field.last[MINE];
    if (take_turns(player, other, late) < 0)
        return -1;
    field_advance(&player->field);
    player->crashed = field_crashed(&player->field, MINE, late);
    return 0;
}

/* Do both see the same, once all turns have come? */
static int compare(void)
{
    for (int i = 0; i < 2; i++)
        if (take_turns(&players[i], &players[1 - i], -1000) < 0)
            return -1;
    int different = 0;
    for (int i = 0; i < FIELD_WIDTH * FIELD_HEIGHT; i++)
    {
        int x = i % FIELD_WIDTH, y = i / FIELD_WIDTH;
        int here = field_cell(&players[0].field, x, y);
        int there = field_cell(&players[1].field, FIELD_WIDTH - 1 - x,
                               FIELD_HEIGHT - 1 - y);
        different += (here == CELL_EMPTY) != (there == CELL_EMPTY);
    }
    return different;
}

static int rounds(int late)
{
    int steps = 0, both = 0;

    for (int round = 0; round < 100; round++)
    {
        memset(players, 0, sizeof(players));
        field_start(&players[0].field);
        field_start(&players[1].field);
        while (!players[0].crashed && !players[1].crashed)
        {
            if (step(&players[0], &players[1], late) < 0
                || step(&players[1], &players[0], late) < 0)
                return -1;
            CHECK(++steps < 1000000);
        }
        both += players[0].crashed && players[1].crashed;
        CHECK(compare() == 0);
    }
    printf("ok     ribbons, %d steps late: %d steps a round, %d of 100 a draw\n",
           late, steps / 100, both);
    return 0;
}

static int lies(void)
{
    struct field field;
    struct turn turn = { FIELD_WIDTH / 2, FIELD_HEIGHT - 9, LEFT, 3 };

    field_start(&field);
    field.step = 5;
    CHECK(field_take_turn(&field, turn));
    turn.step = 4;                      /* no such place then */
    turn.direction = UP;
    CHECK(!field_take_turn(&field, turn));
    turn.x = 1000;
    CHECK(!field_take_turn(&field, turn));
    return 0;
}

int main(void)
{
    srand(1);
    return lies() < 0 || rounds(1) < 0 || rounds(3) < 0
        || rounds(LATE_MAX) < 0;
}
