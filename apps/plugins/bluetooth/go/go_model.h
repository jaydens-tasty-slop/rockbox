/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of go. Plain C, no drawing, tested natively.
 *
 * A point is column + row * size. Black plays first. A stone without
 * liberties after its own captures is not allowed, nor a move that brings back
 * a position seen before (positional superko). After two passes in a row the
 * players mark the dead groups; the score is the area: living stones and the
 * empty points only one colour's living stones reach, komi to White.
 */
#ifndef GO_MODEL_H
#define GO_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#define GO_SIZE_MAX     19
#define GO_POINTS_MAX   (GO_SIZE_MAX * GO_SIZE_MAX)
#define GO_HISTORY_MAX  720     /* positions remembered for superko */
#define GO_MOVES_MAX    720     /* moves listed, for saving the game */
#define GO_HANDICAP_MAX 9
#define GO_PASS         (-1)

enum go_color { GO_EMPTY, GO_BLACK, GO_WHITE };

enum go_legality { GO_LEGAL, GO_OFF_BOARD, GO_OCCUPIED, GO_SUICIDE,
                   GO_REPEATS };

struct go
{
    int size;
    uint8_t point[GO_POINTS_MAX];   /* enum go_color */
    enum go_color to_move;
    int passes;                     /* in a row */
    int last;                       /* the last move: a point or GO_PASS */
    int moves;
    int handicap;                   /* Black's stones placed before play */
    int16_t list[GO_MOVES_MAX];     /* the moves in turn, a point or GO_PASS:
                                       the first GO_MOVES_MAX of them */
    int captured[3];                /* stones each colour has taken */
    bool marking;                   /* after two passes: dead groups */
    uint8_t dead[GO_POINTS_MAX];    /* 1: marked dead */
    uint32_t hash;
    uint32_t history[GO_HISTORY_MAX];
    int history_count;              /* up to GO_HISTORY_MAX, then oldest out */
};

void go_start(struct go *game, int size);
/* Handicap stones, 2 to GO_HANDICAP_MAX, before the first move; White plays
 * first then. The points are GTP's fixed ones, row 0 at the top: the 4-4
 * points (3-3 on boards under 13), the sides' and the centre's */
void go_handicap(struct go *game, int stones);
int go_handicap_points(int size, int stones, int *points);
/* A game read back from a file holds together: sizes, colours, counts and
 * the stones' hash */
bool go_valid(const struct go *game);
enum go_color go_other(enum go_color color);

enum go_legality go_check(const struct go *game, int point);
/* A legal move of the player to move */
void go_play(struct go *game, int point);
/* The second pass in a row starts the marking */
void go_pass(struct go *game);

/* Marking: the group at `point` dead, or alive again */
void go_toggle_dead(struct go *game, int point);
/* Back to play (the players disagree): the marks go */
void go_resume(struct go *game);
/* Points of each, komi not counted; `owner` (may be NULL) gets the colour
 * each point counts for, GO_EMPTY for none */
void go_score(const struct go *game, int *black, int *white, uint8_t *owner);

#endif /* GO_MODEL_H */
