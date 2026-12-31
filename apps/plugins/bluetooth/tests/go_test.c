/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of go (go_model.h) */
#include <stdio.h>
#include "../go/go_model.h"

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

static struct go game;

static int at(int column, int row)
{
    return column + row * game.size;
}

/* Moves in turn; GO_PASS where a player waits */
static void moves(const int *points, int count)
{
    for (int i = 0; i < count; i++)
    {
        if (points[i] == GO_PASS)
            go_pass(&game);
        else
        {
            CHECK(go_check(&game, points[i]) == GO_LEGAL);
            go_play(&game, points[i]);
        }
    }
}

static void capture_and_ko(void)
{
    go_start(&game, 5);
    const int setup[] = { at(1, 0), at(2, 0), at(0, 1), at(1, 1), at(1, 2),
                          at(3, 1), GO_PASS, at(2, 2) };
    moves(setup, 8);
    CHECK(go_check(&game, at(2, 1)) == GO_LEGAL);
    go_play(&game, at(2, 1));               /* Black takes at (1, 1) */
    CHECK(game.point[at(1, 1)] == GO_EMPTY && game.captured[GO_BLACK] == 1);
    CHECK(go_check(&game, at(1, 1)) == GO_REPEATS);     /* ko */
    CHECK(go_check(&game, at(2, 1)) == GO_OCCUPIED);
    CHECK(go_check(&game, 25) == GO_OFF_BOARD);
}

static void suicide(void)
{
    go_start(&game, 5);
    const int setup[] = { at(1, 0), GO_PASS, at(0, 1) };
    moves(setup, 3);
    CHECK(go_check(&game, at(0, 0)) == GO_SUICIDE);     /* White in the corner */
    CHECK(go_check(&game, at(4, 4)) == GO_LEGAL);
}

static void passes_and_score(void)
{
    int black, white;
    uint8_t owner[GO_POINTS_MAX];

    /* Black's wall on column 1, White's on 3, a white stone in Black's land */
    go_start(&game, 5);
    for (int row = 0; row < 5; row++)
    {
        const int pair[] = { at(1, row), at(3, row) };
        moves(pair, 2);
    }
    const int last[] = { GO_PASS, at(0, 2), GO_PASS, GO_PASS };
    moves(last, 4);
    CHECK(game.marking);
    go_score(&game, &black, &white, owner);
    CHECK(black == 5 && white == 11);       /* column 4 is White's */
    go_toggle_dead(&game, at(0, 2));
    go_score(&game, &black, &white, owner);
    CHECK(black == 10 && white == 10);
    CHECK(owner[at(0, 2)] == GO_BLACK && owner[at(2, 2)] == GO_EMPTY);
    go_toggle_dead(&game, at(0, 2));        /* alive again */
    go_score(&game, &black, &white, NULL);
    CHECK(black == 5 && white == 11);
    go_toggle_dead(&game, at(1, 1));        /* the whole wall */
    CHECK(game.dead[at(1, 0)] && game.dead[at(1, 4)]);
    go_resume(&game);
    CHECK(!game.marking && !game.dead[at(1, 0)]);
}

static void big_capture(void)
{
    /* White fills the 19x19 board but one point, Black takes it all back */
    go_start(&game, 19);
    for (int i = 1; i < 19 * 19 - 1; i++)
    {
        game.point[i] = GO_WHITE;
    }
    game.point[0] = GO_EMPTY;
    game.point[19 * 19 - 1] = GO_BLACK;
    CHECK(go_check(&game, 0) == GO_LEGAL);
    go_play(&game, 0);
    CHECK(game.captured[GO_BLACK] == 19 * 19 - 2);
}

static void handicap(void)
{
    int points[GO_HANDICAP_MAX];

    /* GTP's fixed points: D4 Q16 D16 on 19 x 19, row 0 is Black's side */
    CHECK(go_handicap_points(19, 3, points) == 3);
    CHECK(points[0] == 3 + 3 * 19 && points[1] == 15 + 15 * 19);
    CHECK(points[2] == 3 + 15 * 19);
    CHECK(go_handicap_points(19, 9, points) == 9 && points[8] == 9 + 9 * 19);
    CHECK(go_handicap_points(19, 6, points) == 6 && points[5] == 15 + 9 * 19);
    CHECK(go_handicap_points(9, 5, points) == 5);
    CHECK(points[0] == 2 + 2 * 9 && points[4] == 4 + 4 * 9);
    CHECK(go_handicap_points(9, 1, points) == 0);
    CHECK(go_handicap_points(8, 4, points) == 0);

    go_start(&game, 9);
    go_handicap(&game, 4);
    CHECK(game.handicap == 4 && game.to_move == GO_WHITE);
    CHECK(game.point[at(2, 2)] == GO_BLACK && game.point[at(6, 6)] == GO_BLACK);
    CHECK(go_check(&game, at(2, 2)) == GO_OCCUPIED);
    CHECK(go_valid(&game));
    go_play(&game, at(4, 4));
    go_handicap(&game, 2);          /* too late: the game has begun */
    CHECK(game.handicap == 4 && game.point[at(4, 4)] == GO_WHITE);
}

static void list_and_valid(void)
{
    const int played[] = { 40, 41, GO_PASS, 30 };

    go_start(&game, 9);
    moves(played, 4);
    CHECK(game.moves == 4);
    for (int i = 0; i < 4; i++)
        CHECK(game.list[i] == played[i]);
    CHECK(go_valid(&game));
    game.point[0] = GO_WHITE;       /* a stone the hash doesn't know */
    CHECK(!go_valid(&game));
    game.point[0] = GO_EMPTY;
    game.point[9 * 9] = GO_BLACK;   /* off the board */
    CHECK(!go_valid(&game));
    game.point[9 * 9] = GO_EMPTY;
    game.list[2] = 81;
    CHECK(!go_valid(&game));
    game.list[2] = GO_PASS;
    game.to_move = 3;
    CHECK(!go_valid(&game));
    game.to_move = GO_WHITE;
    CHECK(go_valid(&game));
}

int main(void)
{
    capture_and_ko();
    suicide();
    passes_and_score();
    big_capture();
    handicap();
    list_and_valid();
    printf("go_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
