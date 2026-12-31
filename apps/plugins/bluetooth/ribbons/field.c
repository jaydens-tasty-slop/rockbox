/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef MP_NATIVE_TEST
#include <string.h>
#else
#include "plugin.h"
#define memset rb->memset
#endif
#include "field.h"

static const signed char across[] = { 0, 1, 0, -1 };
static const signed char down[] = { -1, 0, 1, 0 };

static bool inside(int x, int y)
{
    return x >= 0 && x < FIELD_WIDTH && y >= 0 && y < FIELD_HEIGHT;
}

void field_start(struct field *field)
{
    memset(field, 0, sizeof(*field));
    field->last[MINE] = (struct turn) {
        .x = FIELD_WIDTH / 2, .y = FIELD_HEIGHT - 6, .direction = UP };
    field->last[THEIRS] = (struct turn) {
        .x = FIELD_WIDTH - 1 - FIELD_WIDTH / 2, .y = 5, .direction = DOWN };
}

void field_advance(struct field *field)
{
    field->step++;
}

/* How far a ribbon has gone since its turn */
static int straight(const struct field *field, enum side side)
{
    int length = field->step - field->last[side].step;

    return length > 0 ? length : 0;
}

void field_head(const struct field *field, enum side side, int *x, int *y)
{
    const struct turn *last = &field->last[side];
    int length = straight(field, side);

    *x = last->x + across[last->direction] * length;
    *y = last->y + down[last->direction] * length;
}

/* Is it on the straight part, but for the newest `unsure` cells? */
static bool on_straight(const struct field *field, enum side side, int x,
                        int y, int unsure)
{
    const struct turn *last = &field->last[side];
    int dx = x - last->x, dy = y - last->y;
    int along = dx * across[last->direction] + dy * down[last->direction];
    int beside = dx * down[last->direction] - dy * across[last->direction];

    return beside == 0 && along >= 0
        && along <= straight(field, side) - unsure;
}

enum cell field_cell(const struct field *field, int x, int y)
{
    if (field->cells[y][x] != CELL_EMPTY)
        return field->cells[y][x];
    if (on_straight(field, MINE, x, y, 0))
        return CELL_MINE;
    return on_straight(field, THEIRS, x, y, 0) ? CELL_THEIRS : CELL_EMPTY;
}

bool field_crashed(const struct field *field, enum side side, int unsure)
{
    int x, y;

    field_head(field, side, &x, &y);
    return !inside(x, y) || field->cells[y][x] != CELL_EMPTY
        || on_straight(field, side == MINE ? THEIRS : MINE, x, y, unsure);
}

/* ---- Turning ---- */

/* The straight part up to the new turn becomes fixed */
static void begin_straight(struct field *field, enum side side,
                           struct turn turn)
{
    struct turn *last = &field->last[side];
    int length = turn.step - last->step;

    for (int i = 0; i < length; i++)
    {
        int x = last->x + across[last->direction] * i;
        int y = last->y + down[last->direction] * i;
        if (inside(x, y) && field->cells[y][x] == CELL_EMPTY)
            field->cells[y][x] = side == MINE ? CELL_MINE : CELL_THEIRS;
    }
    *last = turn;
}

static bool is_sideways(enum direction from, enum direction to)
{
    return (from + to) % 2 == 1;
}

bool field_turn(struct field *field, enum side side, enum direction direction)
{
    struct turn turn = { .direction = direction, .step = field->step };

    if (!is_sideways(field->last[side].direction, direction)
        || straight(field, side) == 0)
        return false;
    field_head(field, side, &turn.x, &turn.y);
    begin_straight(field, side, turn);
    return true;
}

bool field_take_turn(struct field *field, struct turn turn)
{
    const struct turn *last = &field->last[THEIRS];
    int length = turn.step - last->step;

    turn.x = FIELD_WIDTH - 1 - turn.x;
    turn.y = FIELD_HEIGHT - 1 - turn.y;
    turn.direction = (turn.direction + 2) % 4;
    if (!inside(turn.x, turn.y) || length <= 0
        || !is_sideways(last->direction, turn.direction)
        || turn.x != last->x + across[last->direction] * length
        || turn.y != last->y + down[last->direction] * length)
        return false;
    begin_straight(field, THEIRS, turn);
    return true;
}
