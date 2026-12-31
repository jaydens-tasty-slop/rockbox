/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What goes to the other player and comes from there */
#include "chat.h"

#define TELL_TICKS  HZ

/* The first byte of a message */
enum { MESSAGE_PIECE, MESSAGE_DRAWING };

static struct note going, coming;
static int next_row = NOTE_HEIGHT;      /* of `going`; NOTE_HEIGHT: all gone */
static long told_at;

void outbox_clear(void)
{
    next_row = NOTE_HEIGHT;
    note_clear(&coming);
    told_at = *rb->current_tick - TELL_TICKS;
}

bool outbox_is_busy(void) { return next_row < NOTE_HEIGHT; }

void outbox_send(const struct note *note)
{
    going = *note;
    next_row = 0;
    outbox_poll();
}

void outbox_poll(void)
{
    uint8_t message[1 + NOTE_PIECE_MAX] = { MESSAGE_PIECE };

    while (outbox_is_busy())
    {
        int row = next_row;
        int size = note_pack(&going, &row, message + 1);
        if (!mp_send(message, 1 + size))
            return;                     /* the link is full: later */
        next_row = row;
    }
}

void outbox_tell_drawing(void)
{
    static const uint8_t message = MESSAGE_DRAWING;

    if (*rb->current_tick - told_at < TELL_TICKS)
        return;
    told_at = *rb->current_tick;
    mp_send_latest(&message, 1);
}

void chat_message(const uint8_t *data, int size)
{
    if (size < 1)
        return;
    if (data[0] == MESSAGE_DRAWING)
        chat_log_they_draw();
    else if (data[0] == MESSAGE_PIECE
             && note_unpack(&coming, data + 1, size - 1) == NOTE_WHOLE)
        chat_log_add(&coming, false);
}
