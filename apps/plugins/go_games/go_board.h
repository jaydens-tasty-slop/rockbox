/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A go board that follows a record. Plain C, tested natively.
 *
 * The rules are those of bluetooth/go/go_model.h, but this one plays whatever
 * the record has: stones of either colour in any order, stones set up or taken
 * away, and moves that the rules forbid. It says so and goes on.
 *
 * A point is column + row * columns; row 0 is the lowest, as in "A1".
 */
#ifndef GO_BOARD_H
#define GO_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#define GO_BOARD_MAX    19
#define GO_BOARD_POINTS (GO_BOARD_MAX * GO_BOARD_MAX)
#define GO_NOWHERE      (-1)

enum go_stone { GO_NONE, GO_BLACK_STONE, GO_WHITE_STONE };

enum go_note { GO_FINE, GO_ON_A_STONE, GO_BREAKS_KO, GO_TAKES_ITSELF };

struct go_board
{
    int columns, rows;
    uint8_t point[GO_BOARD_POINTS];     /* enum go_stone */
    int taken[3];                       /* by each colour */
    int ko;                             /* may not be played now */
    int last;                           /* the last move */
    enum go_note note;                  /* on that */
    int last_taken;                     /* stones it took */
};

void go_board_start(struct go_board *board, int columns, int rows);
void go_board_play(struct go_board *board, int point, enum go_stone stone);
void go_board_pass(struct go_board *board);
/* GO_NONE takes the stone there away */
void go_board_set(struct go_board *board, int point, enum go_stone stone);

/* "Q16": the letters have no I. 4 bytes. */
void go_board_name(int columns, int point, char *name);

#endif /* GO_BOARD_H */
