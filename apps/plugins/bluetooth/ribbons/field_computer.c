/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The computer goes where there is most room */
#ifdef MP_NATIVE_TEST
#include <string.h>
#else
#include "plugin.h"
#define memset rb->memset
#endif
#include "field.h"

#define ROOM_ENOUGH     300     /* more is not better */
#define LOOK_AHEAD      6
#define WHIM            40      /* turns for no reason, once in so many */

static uint8_t seen[(FIELD_WIDTH * FIELD_HEIGHT + 7) / 8];
static uint16_t queue[ROOM_ENOUGH + 4];

static const signed char across[] = { 0, 1, 0, -1 };
static const signed char down[] = { -1, 0, 1, 0 };

static bool is_free(const struct field *field, int x, int y)
{
    return x >= 0 && x < FIELD_WIDTH && y >= 0 && y < FIELD_HEIGHT
        && field_cell(field, x, y) == CELL_EMPTY;
}

/* Adds a free place not seen yet to the queue; returns its new length */
static int look_at(const struct field *field, int x, int y, int count)
{
    int place = y * FIELD_WIDTH + x;

    if (!is_free(field, x, y) || seen[place / 8] >> (place % 8) & 1)
        return count;
    seen[place / 8] |= 1 << (place % 8);
    queue[count] = place;
    return count + 1;
}

/* How many cells can be reached from there, up to ROOM_ENOUGH */
static int room_from(const struct field *field, int x, int y)
{
    int count;

    memset(seen, 0, sizeof(seen));
    count = look_at(field, x, y, 0);
    for (int i = 0; i < count && count < ROOM_ENOUGH; i++)
        for (int way = UP; way <= LEFT; way++)
            count = look_at(field, queue[i] % FIELD_WIDTH + across[way],
                            queue[i] / FIELD_WIDTH + down[way], count);
    return count < ROOM_ENOUGH ? count : ROOM_ENOUGH;
}

static int free_ahead(const struct field *field, int x, int y, int way)
{
    int length = 0;

    while (length < LOOK_AHEAD
           && is_free(field, x + across[way] * (length + 1),
                      y + down[way] * (length + 1)))
        length++;
    return length;
}

enum direction field_computers_way(const struct field *field,
                                   int (*random)(void))
{
    int ahead = field->last[THEIRS].direction, best = ahead, best_value = -1;
    int x, y;

    field_head(field, THEIRS, &x, &y);
    if (free_ahead(field, x, y, ahead) >= LOOK_AHEAD && random() % WHIM != 0)
        return ahead;
    for (int side = -1; side <= 1; side++)
    {
        int way = (ahead + side + 4) % 4;
        int value = room_from(field, x + across[way], y + down[way]) * 8
                  + free_ahead(field, x, y, way) + random() % 3;
        if (value > best_value)
        {
            best = way;
            best_value = value;
        }
    }
    return best;
}
