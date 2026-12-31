/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "loop.h"
#include "lib/ui/ui_numbers.h"

#define SHORTEST      500               /* ms between A and B */
#define REACTION_TIME 200               /* ms from hearing it to the button */
#define END_MARGIN    400               /* before the player's next song */

/* After a jump the player still tells the old position for a moment */
#define JUMP_TICKS    (HZ / 2)

static int marks[MARK_COUNT] = { NO_MARK, NO_MARK };
static uint32_t marked_song;
static long jumped_at;
static bool is_jumping;

int loop_mark(enum mark mark)
{
    return marks[mark];
}

bool loop_is_on(void)
{
    return marks[MARK_A] != NO_MARK;
}

void loop_clear(void)
{
    marks[MARK_A] = marks[MARK_B] = NO_MARK;
}

void loop_set(enum mark mark, int position, const struct song *song)
{
    int low = 0, high = song->length;

    /* without an A it repeats from the start */
    if (mark == MARK_B)
        low = MAX(marks[MARK_A], 0) + SHORTEST;
    if (mark == MARK_A && marks[MARK_B] != NO_MARK)
        high = marks[MARK_B] - SHORTEST;
    marks[mark] = ui_clamp(position, low, high);
    marked_song = song->id;
    /* a part needs a start */
    if (mark == MARK_B && !loop_is_on())
        marks[MARK_A] = 0;
}

/* Marking beyond the other end starts a new part */
void loop_mark_now(enum mark mark, const struct song *song)
{
    int position = MAX(song->position - REACTION_TIME, 0);
    enum mark other = mark == MARK_A ? MARK_B : MARK_A;
    bool is_beyond = mark == MARK_A ? position >= marks[MARK_B]
                                    : position <= marks[MARK_A];

    if (marks[other] != NO_MARK && is_beyond)
        marks[other] = NO_MARK;
    loop_set(mark, position, song);
}

static bool has_passed_end(const struct song *song)
{
    int end = marks[MARK_B] != NO_MARK ? marks[MARK_B]
                                       : song->length - END_MARGIN;

    return song->position >= end;
}

static bool is_still_jumping(void)
{
    if (is_jumping && TIME_AFTER(*rb->current_tick, jumped_at + JUMP_TICKS))
        is_jumping = false;
    return is_jumping;
}

bool loop_poll(const struct song *song)
{
    if (!loop_is_on())
        return false;
    if (!song->is_there || song->id != marked_song) {
        loop_clear();
        return true;
    }
    if (!is_still_jumping() && !song->is_paused && has_passed_end(song)) {
        is_jumping = true;
        jumped_at = *rb->current_tick;
        song_seek(marks[MARK_A]);
    }
    return false;
}
