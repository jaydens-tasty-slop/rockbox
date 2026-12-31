/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Two ribbons grow over a field and must not run into anything. Plain C.
 *
 * Both players count the same steps. A ribbon only needs telling when it
 * turns; until then the other side draws it straight on. A turn that arrives
 * late says at which step it was, so the ribbon is put right. Each player
 * decides about the own crash only.
 *
 * Everyone sees the own ribbon start at the bottom: what comes from the other
 * side is turned around (field_take_turn()).
 */
#ifndef RIBBONS_FIELD_H
#define RIBBONS_FIELD_H

#include <stdbool.h>
#include <stdint.h>

#define FIELD_WIDTH     40
#define FIELD_HEIGHT    48

enum side { MINE, THEIRS };
enum direction { UP, RIGHT, DOWN, LEFT };
enum cell { CELL_EMPTY, CELL_MINE, CELL_THEIRS };

/* Where a ribbon last turned, and since when it goes straight on */
struct turn
{
    int x, y;
    enum direction direction;
    int step;
};

struct field
{
    uint8_t cells[FIELD_HEIGHT][FIELD_WIDTH];   /* up to the last turns */
    struct turn last[2];
    int step;
};

void field_start(struct field *field);
/* One step for both. Then look for crashes. */
void field_advance(struct field *field);
void field_head(const struct field *field, enum side side, int *x, int *y);
/* What is there now, straight parts included */
enum cell field_cell(const struct field *field, int x, int y);

/* false: not a turn (straight on, or back), nothing happened */
bool field_turn(struct field *field, enum side side, enum direction direction);
/* The other player's, in their view. false: it can't be so. */
bool field_take_turn(struct field *field, struct turn turn);

/* Has that ribbon run into something? The other one's newest `unsure` cells
 * don't count: it may have turned, and the word is still on its way. */
bool field_crashed(const struct field *field, enum side side, int unsure);

/* ---- field_computer.c ---- */
/* Where the computer goes next, for its ribbon THEIRS; `random` as rand() */
enum direction field_computers_way(const struct field *field,
                                   int (*random)(void));

#endif /* RIBBONS_FIELD_H */
