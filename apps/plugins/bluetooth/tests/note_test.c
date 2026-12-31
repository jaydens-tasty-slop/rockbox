/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tests of rocktochat/note.c */
#include <stdio.h>
#include <string.h>
#include "../rocktochat/note.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED note_test.c:%d: %s\n", __LINE__, #what); return 1; } } while (0)

static struct note sent, got;

/* 0, or 1 if the note did not arrive as it was sent */
static int check_trip(int pieces_wanted)
{
    uint8_t piece[NOTE_PIECE_MAX];
    int row = 0, pieces = 0;
    enum note_arrival arrival = NOTE_PART;

    memset(&got, 0xA5, sizeof(got));        /* another note's leftovers */
    while (row < NOTE_HEIGHT)
    {
        CHECK(arrival == NOTE_PART);
        int size = note_pack(&sent, &row, piece);
        CHECK(size <= NOTE_PIECE_MAX);
        arrival = note_unpack(&got, piece, size);
        pieces++;
    }
    CHECK(arrival == NOTE_WHOLE);
    CHECK(memcmp(&sent, &got, sizeof(got)) == 0);
    CHECK(pieces == pieces_wanted);
    return 0;
}

int main(void)
{
    uint8_t piece[NOTE_PIECE_MAX] = { NOTE_HEIGHT - 1, 3 };
    int x = 0;

    note_clear(&sent);
    CHECK(note_is_empty(&sent));
    note_set(&sent, 5, 0, true);
    CHECK(check_trip(1) == 0);
    note_set(&sent, 109, NOTE_HEIGHT - 1, true);
    CHECK(check_trip(2) == 0);                          /* the middle is left out */
    note_line(&sent, 0, 0, NOTE_WIDTH - 1, NOTE_HEIGHT - 1, 3, true);
    CHECK(check_trip(5) == 0);

    note_line(&sent, -50, -50, 500, 300, 7, false);     /* far outside */
    note_line(&sent, 0, 0, NOTE_WIDTH - 1, NOTE_HEIGHT - 1, 7, false);
    CHECK(!note_get(&sent, 55, 28));
    note_clear(&sent);
    note_line(&sent, 10, 4, 20, 4, 1, true);
    CHECK(note_next_run(&sent, 4, &x) == 11 && x == 10);
    x = 21;
    CHECK(note_next_run(&sent, 4, &x) == 0);

    CHECK(note_unpack(&got, piece, 2 + 2 * NOTE_ROW_BYTES) == NOTE_BAD);
    CHECK(note_unpack(&got, piece, 2 + NOTE_ROW_BYTES) == NOTE_WHOLE);
    CHECK(note_unpack(&got, piece, 1) == NOTE_BAD);
    CHECK(note_unpack(&got, piece, 5) == NOTE_BAD);
    printf("ok     notes\n");
    return 0;
}
