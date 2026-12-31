/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of checkers and the computer's play (checkers_model.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../checkers/checkers_model.h"

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

#define FIRST_MAN   CHECKERS_PIECE
#define SECOND_MAN  (CHECKERS_PIECE | CHECKERS_SECOND)

static struct checkers empty_board(int to_move)
{
    struct checkers game;

    memset(&game, 0, sizeof(game));
    game.to_move = to_move;
    return game;
}

static int at(int column, int row)
{
    int square = checkers_square_at(column, row);

    if (square < 0)
    {
        printf("(%d, %d) is a light square\n", column, row);
        exit(1);
    }
    return square;
}

static void squares(void)
{
    for (int square = 0; square < CHECKERS_SQUARES; square++)
    {
        int column, row;

        checkers_place(square, &column, &row);
        CHECK(checkers_square_at(column, row) == square);
    }
    CHECK(checkers_square_at(1, 0) == -1);
    CHECK(checkers_square_at(8, 0) == -1);
}

static void opening(void)
{
    struct checkers game;
    struct checkers_move moves[CHECKERS_MOVES_MAX];

    checkers_start(&game);
    CHECK(checkers_moves(&game, moves) == 7);
    CHECK(checkers_end(&game) == CHECKERS_PLAYING);
}

static void taking_is_compulsory(void)
{
    struct checkers game = empty_board(0);
    struct checkers_move moves[CHECKERS_MOVES_MAX];

    game.square[at(2, 2)] = FIRST_MAN;
    game.square[at(3, 3)] = SECOND_MAN;
    game.square[at(6, 0)] = FIRST_MAN;      /* could step, mustn't */
    CHECK(checkers_moves(&game, moves) == 1);
    CHECK(moves[0].from == at(2, 2) && moves[0].length == 1
          && moves[0].to[0] == at(4, 4));
    checkers_play(&game, &moves[0]);
    CHECK(game.square[at(3, 3)] == 0 && game.square[at(4, 4)] == FIRST_MAN);
    CHECK(checkers_end(&game) == CHECKERS_FIRST_WON);
}

static void jumps_go_on(void)
{
    struct checkers game = empty_board(0);
    struct checkers_move moves[CHECKERS_MOVES_MAX];

    game.square[at(0, 0)] = FIRST_MAN;
    game.square[at(1, 1)] = SECOND_MAN;
    game.square[at(3, 3)] = SECOND_MAN;
    game.square[at(7, 7)] = SECOND_MAN;
    CHECK(checkers_moves(&game, moves) == 1);
    CHECK(moves[0].length == 2 && moves[0].to[1] == at(4, 4));
    CHECK(checkers_is_legal(&game, &moves[0]));
    moves[0].length = 1;                    /* stopping halfway is not */
    CHECK(!checkers_is_legal(&game, &moves[0]));
}

static void crowning_ends_a_jump(void)
{
    struct checkers game = empty_board(0);
    struct checkers_move moves[CHECKERS_MOVES_MAX];

    game.square[at(1, 5)] = FIRST_MAN;
    game.square[at(2, 6)] = SECOND_MAN;
    game.square[at(4, 6)] = SECOND_MAN;     /* a king could take it next */
    CHECK(checkers_moves(&game, moves) == 1);
    CHECK(moves[0].length == 1 && moves[0].to[0] == at(3, 7));
    checkers_play(&game, &moves[0]);
    CHECK(game.square[at(3, 7)] == (FIRST_MAN | CHECKERS_KING));
}

static void men_take_forward_only(void)
{
    struct checkers game = empty_board(1);
    struct checkers_move moves[CHECKERS_MOVES_MAX];

    game.square[at(3, 3)] = SECOND_MAN;
    game.square[at(4, 4)] = FIRST_MAN;      /* behind it, for the second */
    game.square[at(2, 2)] = FIRST_MAN;
    CHECK(checkers_moves(&game, moves) == 1 && moves[0].to[0] == at(1, 1));
    game.square[at(3, 3)] |= CHECKERS_KING; /* a king takes both ways */
    CHECK(checkers_moves(&game, moves) == 2);
}

static void quiet_kings_draw(void)
{
    struct checkers game = empty_board(0);
    struct checkers_move king = { at(0, 0), 1, { at(1, 1) } };
    struct checkers_move man = { at(6, 6), 1, { at(5, 5) } };

    game.square[at(0, 0)] = FIRST_MAN | CHECKERS_KING;
    game.square[at(6, 6)] = SECOND_MAN;
    game.quiet = CHECKERS_QUIET_DRAW - 2;
    checkers_play(&game, &king);
    CHECK(game.quiet == CHECKERS_QUIET_DRAW - 1);
    checkers_play(&game, &man);             /* a man moved: not quiet */
    CHECK(game.quiet == 0 && checkers_end(&game) == CHECKERS_PLAYING);
    game.quiet = CHECKERS_QUIET_DRAW - 1;
    king = (struct checkers_move) { at(1, 1), 1, { at(2, 2) } };
    checkers_play(&game, &king);
    CHECK(checkers_end(&game) == CHECKERS_DRAW);
}

/* Two computers, `depth` for the first player: how it ended */
static enum checkers_end computer_game(int first_depth, int second_depth,
                                       uint32_t seed)
{
    struct checkers game;
    int plies = 0;

    checkers_start(&game);
    while (checkers_end(&game) == CHECKERS_PLAYING && plies++ < 400)
    {
        int depth = game.to_move == 0 ? first_depth : second_depth;
        struct checkers_move move = checkers_think(&game, depth, 30000,
                                                   seed + plies, NULL);

        CHECK(checkers_is_legal(&game, &move));
        if (!checkers_is_legal(&game, &move))
            break;
        checkers_play(&game, &move);
    }
    CHECK(plies < 400);
    return checkers_end(&game);
}

static void computer(void)
{
    int deeper = 0, shallower = 0;

    for (uint32_t seed = 1; seed <= 6; seed++)
    {
        bool deeper_first = seed % 2;
        enum checkers_end end = deeper_first ? computer_game(5, 1, seed)
                                             : computer_game(1, 5, seed);

        if (end == (deeper_first ? CHECKERS_FIRST_WON : CHECKERS_SECOND_WON))
            deeper++;
        else if (end != CHECKERS_DRAW)
            shallower++;
    }
    printf("checkers: 5 moves ahead against 1: %d won, %d lost\n", deeper,
           shallower);
    CHECK(deeper > shallower);
}

static int times_asked;

static bool at_once(void)
{
    times_asked++;
    return true;
}

static void hurried(void)
{
    struct checkers game;
    struct checkers_move move;

    checkers_start(&game);
    move = checkers_think(&game, 8, 150000, 1, at_once);
    CHECK(checkers_is_legal(&game, &move));
    CHECK(times_asked > 1 && times_asked < 20);
}

int main(void)
{
    squares();
    opening();
    taking_is_compulsory();
    jumps_go_on();
    crowning_ends_a_jump();
    men_take_forward_only();
    quiet_kings_draw();
    computer();
    hurried();
    printf("checkers_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
