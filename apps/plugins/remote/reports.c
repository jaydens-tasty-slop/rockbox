/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "reports.h"

#define QUEUE_SIZE  32
#define KEPT_FREE   4           /* for the mouse buttons */
#define MOVE_MAX    127         /* in one report */

struct report
{
    enum report_kind kind;
    uint16_t code;              /* 0: let go */
};

static const struct sender *sender;
static struct report queue[QUEUE_SIZE];
static int first, count;
static uint8_t wanted_buttons;  /* once all that waits is sent */
static uint8_t sent_buttons;
static int move_x, move_y, scroll;      /* not sent yet */

void reports_begin(const struct sender *new_sender)
{
    sender = new_sender;
    first = count = 0;
    wanted_buttons = sent_buttons = 0;
    move_x = move_y = scroll = 0;
}

static void add(enum report_kind kind, uint16_t code)
{
    queue[(first + count++) % QUEUE_SIZE] = (struct report) { kind, code };
}

void reports_tap(enum report_kind kind, uint16_t code)
{
    uint8_t held = kind == REPORT_BUTTONS ? wanted_buttons : 0;

    if (count + 2 > QUEUE_SIZE - KEPT_FREE)
        return;
    add(kind, code | held);
    add(kind, held);
}

void reports_hold(uint8_t buttons)
{
    if (buttons == wanted_buttons)
        return;
    wanted_buttons = buttons;
    if (count < QUEUE_SIZE)     /* else at the end of reports_send() */
        add(REPORT_BUTTONS, buttons);
}

void reports_move(int dx, int dy)
{
    move_x += dx;
    move_y += dy;
}

void reports_scroll(int lines)
{
    scroll += lines;
}

bool reports_waiting(void)
{
    return count > 0;
}

static int part(int distance)
{
    return distance > MOVE_MAX ? MOVE_MAX
         : distance < -MOVE_MAX ? -MOVE_MAX : distance;
}

static bool send_movement(void)
{
    int x = part(move_x), y = part(move_y), wheel = part(scroll);

    if (x == 0 && y == 0 && wheel == 0)
        return true;
    if (!sender->mouse(sent_buttons, x, y, wheel))
        return false;
    move_x -= x;
    move_y -= y;
    scroll -= wheel;
    return true;
}

static bool send_buttons(uint8_t buttons)
{
    if (!sender->mouse(buttons, 0, 0, 0))
        return false;
    sent_buttons = buttons;
    return true;
}

static bool send_first(void)
{
    struct report report = queue[first];

    switch (report.kind)
    {
    case REPORT_KEY:
        return sender->key(report.code >> 8, report.code & 0xff);
    case REPORT_MEDIA:
        return sender->media(report.code);
    case REPORT_BUTTONS:
        /* what moved before a click belongs before it */
        while (move_x || move_y || scroll)
            if (!send_movement())
                return false;
        return send_buttons(report.code);
    default:
        return true;
    }
}

void reports_send(void)
{
    while (count > 0)
    {
        if (!send_first())
            return;
        first = (first + 1) % QUEUE_SIZE;
        count--;
    }
    if (sent_buttons == wanted_buttons || send_buttons(wanted_buttons))
        send_movement();
}

#ifndef REMOTE_NATIVE_TEST
void reports_finish(void)
{
    long until = *rb->current_tick + HZ / 2;

    reports_hold(0);
    do
    {
        reports_send();
        rb->sleep(1);
    } while (reports_waiting() && TIME_BEFORE(*rb->current_tick, until));
}
#endif
