/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The computer's go (go_ai.h): legal moves, a capture it must see, games
 * against itself with far fewer playouts, and its speed */
#include <stdio.h>
#include <time.h>
#include "../go/go_ai.h"

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

#define KOMI 15                         /* 7.5 */

static struct go game;

static int at(int column, int row)
{
    return column + row * game.size;
}

static int think(int playouts, uint32_t seed)
{
    go_ai_begin(&game, KOMI, seed);
    go_ai_think(playouts);
    return go_ai_choice();
}

/* Black to move takes six white stones in atari at (6, 4); anywhere else
 * White runs out there and the game turns */
static void capture(void)
{
    int choice;

    go_start(&game, 9);
    for (int column = 0; column <= 5; column++) {
        game.point[at(column, 3)] = GO_BLACK;
        game.point[at(column, 4)] = GO_WHITE;
        game.point[at(column, 5)] = GO_BLACK;
    }
    choice = think(3000, 1);
    CHECK(choice == at(6, 4));
    if (choice != at(6, 4))
        printf("capture: chose %d\n", choice);
}

/* One game; `strong` plays Black if strong_black. Returns Black's lead in
 * halves, the dead stones as the computer sees them at the end. */
static int match(int strong, int weak, bool strong_black, uint32_t seed)
{
    uint8_t dead[GO_POINTS_MAX];
    int black, white;

    go_start(&game, 9);
    while (!game.marking && game.moves < 200) {
        bool strong_turn = (game.to_move == GO_BLACK) == strong_black;
        int move = think(strong_turn ? strong : weak, seed++);

        if (move == GO_PASS)
            go_pass(&game);
        else {
            CHECK(go_check(&game, move) == GO_LEGAL);
            go_play(&game, move);
        }
    }
    go_ai_begin(&game, KOMI, seed);
    go_ai_think(3000);
    go_ai_dead(dead);
    for (int p = 0; p < 81; p++)
        if (dead[p] && !game.dead[p])
            go_toggle_dead(&game, p);
    go_score(&game, &black, &white, NULL);
    return 2 * (black - white) - KOMI;
}

static void strength(void)
{
    int won = 0, played = 4;

    for (int i = 0; i < played; i++) {
        int lead = match(1000, 30, i % 2 == 0, 100 + i * 977);

        won += (i % 2 == 0) == (lead > 0);
    }
    printf("go_ai: 1000 playouts against 30: %d of %d won\n", won, played);
    CHECK(won >= played - 1);
}

static void speed(void)
{
    clock_t start;
    double seconds;

    go_start(&game, 9);
    start = clock();
    go_ai_begin(&game, KOMI, 7);
    go_ai_think(20000);
    seconds = (double)(clock() - start) / CLOCKS_PER_SEC;
    printf("go_ai: %.0f games a second on an empty 9x9 here\n", 20000 / seconds);
    CHECK(go_ai_choice() != GO_PASS);
}

/* A finished game: walls down columns 3 and 5, a white stone left in
 * Black's side at (1, 1). Only it is dead. */
static void dead_stones(void)
{
    uint8_t dead[GO_POINTS_MAX];
    int marked = 0;

    go_start(&game, 9);
    for (int row = 0; row < 9; row++) {
        game.point[at(3, row)] = GO_BLACK;
        game.point[at(5, row)] = GO_WHITE;
    }
    game.point[at(1, 1)] = GO_WHITE;
    for (int row = 0; row < 9; row++)
        game.point[at(4, row)] = row % 2 ? GO_BLACK : GO_WHITE;
    game.passes = 2;
    go_ai_begin(&game, KOMI, 3);
    go_ai_think(500);
    go_ai_dead(dead);
    for (int point = 0; point < 81; point++)
        marked += dead[point];
    CHECK(dead[at(1, 1)]);
    CHECK(marked == 1);
    if (marked != 1 || !dead[at(1, 1)])
        printf("dead_stones: %d marked\n", marked);
}

/* 9x9 at most */
static void sizes(void)
{
    go_start(&game, 13);
    CHECK(!go_ai_begin(&game, KOMI, 1));
    go_start(&game, 9);
    CHECK(go_ai_begin(&game, KOMI, 1));
}

int main(void)
{
    sizes();
    dead_stones();
    capture();
    strength();
    speed();
    printf("go_ai_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
