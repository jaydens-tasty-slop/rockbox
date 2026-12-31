/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef MP_NATIVE_TEST
#include <string.h>
#else
#include "plugin.h"
#define memcpy rb->memcpy
#define memset rb->memset
#endif
#include "note.h"

/* The first byte of a piece is its first row; the second: */
#define PIECE_FIRST 1
#define PIECE_LAST  2

void note_clear(struct note *note)
{
    memset(note, 0, sizeof(*note));
}

static bool row_is_empty(const struct note *note, int y)
{
    for (int i = 0; i < NOTE_ROW_BYTES; i++)
        if (note->rows[y][i])
            return false;
    return true;
}

/* The first row from y on with something in it, or NOTE_HEIGHT */
static int next_used_row(const struct note *note, int y)
{
    while (y < NOTE_HEIGHT && row_is_empty(note, y))
        y++;
    return y;
}

bool note_is_empty(const struct note *note)
{
    return next_used_row(note, 0) == NOTE_HEIGHT;
}

/* ---- Pixels ---- */

static bool inside(int x, int y)
{
    return x >= 0 && x < NOTE_WIDTH && y >= 0 && y < NOTE_HEIGHT;
}

bool note_get(const struct note *note, int x, int y)
{
    return inside(x, y) && (note->rows[y][x / 8] >> (x % 8) & 1);
}

void note_set(struct note *note, int x, int y, bool ink)
{
    if (!inside(x, y))
        return;
    if (ink)
        note->rows[y][x / 8] |= 1 << (x % 8);
    else
        note->rows[y][x / 8] &= ~(1 << (x % 8));
}

/* The pen's tip: a square, from 4 pixels on without its corners */
static void dot(struct note *note, int x, int y, int size, bool ink)
{
    for (int i = 0; i < size * size; i++)
    {
        int column = i % size, row = i / size;
        bool corner = (column == 0 || column == size - 1)
                   && (row == 0 || row == size - 1);
        if (!corner || size < 4)
            note_set(note, x - size / 2 + column, y - size / 2 + row, ink);
    }
}

static int magnitude(int value) { return value < 0 ? -value : value; }

void note_line(struct note *note, int x0, int y0, int x1, int y1, int size,
               bool ink)
{
    int across = magnitude(x1 - x0), down = magnitude(y1 - y0);
    int steps = across > down ? across : down;

    dot(note, x0, y0, size, ink);
    for (int i = 1; i <= steps; i++)
        dot(note, x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps,
            size, ink);
}

int note_next_run(const struct note *note, int y, int *x)
{
    int start = *x, end;

    while (start < NOTE_WIDTH && !note_get(note, start, y))
        start++;
    end = start;
    while (end < NOTE_WIDTH && note_get(note, end, y))
        end++;
    *x = start;
    return end - start;
}

/* ---- On its way ---- */

int note_pack(const struct note *note, int *row, uint8_t *piece)
{
    bool first = *row == 0;
    int start = next_used_row(note, *row);
    int count = NOTE_HEIGHT - start;

    if (count > NOTE_PIECE_ROWS)
        count = NOTE_PIECE_ROWS;
    memcpy(piece + 2, note->rows[start], count * NOTE_ROW_BYTES);
    *row = next_used_row(note, start + count);
    piece[0] = start;
    piece[1] = (first ? PIECE_FIRST : 0)
             | (*row == NOTE_HEIGHT ? PIECE_LAST : 0);
    return 2 + count * NOTE_ROW_BYTES;
}

enum note_arrival note_unpack(struct note *note, const uint8_t *piece,
                              int size)
{
    int rows = (size - 2) / NOTE_ROW_BYTES;

    if (size < 2 || (size - 2) % NOTE_ROW_BYTES != 0
        || piece[0] + rows > NOTE_HEIGHT)
        return NOTE_BAD;
    if (piece[1] & PIECE_FIRST)
        note_clear(note);
    memcpy(note->rows[piece[0]], piece + 2, rows * NOTE_ROW_BYTES);
    return piece[1] & PIECE_LAST ? NOTE_WHOLE : NOTE_PART;
}
