/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A note: a small drawing in one colour. Plain C, no screen. */
#ifndef ROCKTOCHAT_NOTE_H
#define ROCKTOCHAT_NOTE_H

#include <stdbool.h>
#include <stdint.h>

/* Once on the small screens, twice as large on the others */
#define NOTE_WIDTH      110
#define NOTE_HEIGHT     56
#define NOTE_ROW_BYTES  ((NOTE_WIDTH + 7) / 8)

struct note
{
    uint8_t rows[NOTE_HEIGHT][NOTE_ROW_BYTES];
};

void note_clear(struct note *note);
bool note_is_empty(const struct note *note);
bool note_get(const struct note *note, int x, int y);
void note_set(struct note *note, int x, int y, bool ink);
/* With a pen `size` pixels wide; without `ink` it erases */
void note_line(struct note *note, int x0, int y0, int x1, int y1, int size,
               bool ink);
/* The next stretch of ink in row y from *x on: returns its length and puts its
 * start in *x; 0: no more */
int note_next_run(const struct note *note, int y, int *x);

/* A note travels in pieces of a few rows; empty rows are left out. */
#define NOTE_PIECE_ROWS 12
#define NOTE_PIECE_MAX  (2 + NOTE_PIECE_ROWS * NOTE_ROW_BYTES)

/* The piece from *row on: returns its size and moves *row past it. After the
 * last one *row is NOTE_HEIGHT. */
int note_pack(const struct note *note, int *row, uint8_t *piece);

enum note_arrival { NOTE_BAD, NOTE_PART, NOTE_WHOLE };
/* The pieces of a note in their order, into one that starts from anything */
enum note_arrival note_unpack(struct note *note, const uint8_t *piece,
                              int size);

#endif /* ROCKTOCHAT_NOTE_H */
