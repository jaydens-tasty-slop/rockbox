/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The clicker's queue: a computer that takes few reports must still end with
 * every key let go and the pointer where it belongs */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reports.h"

#define CHECK(ok) do { if (!(ok)) { \
    printf("FAILED reports:%d: %s\n", __LINE__, #ok); exit(1); } } while (0)

static int room;                /* reports it takes until the next poll */
static int key, media, buttons, x, y, wheel;
static int presses, clicks, clicked_at_x;

static bool taken(void) { return room > 0 && room--; }

static bool host_key(uint8_t mods, uint8_t code)
{
    (void)mods;
    if (!taken())
        return false;
    presses += code != 0 && key == 0;
    key = code;
    return true;
}

static bool host_media(uint16_t usage)
{
    if (!taken())
        return false;
    presses += usage != 0 && media == 0;
    media = usage;
    return true;
}

static bool host_mouse(uint8_t held, int8_t dx, int8_t dy, int8_t lines)
{
    if (!taken())
        return false;
    x += dx, y += dy, wheel += lines;
    if ((held & MOUSE_LEFT) && !(buttons & MOUSE_LEFT))
        clicks++, clicked_at_x = x;
    buttons = held;
    return true;
}

static const struct sender host = {
    .key = host_key, .media = host_media, .mouse = host_mouse,
};

static void begin(void)
{
    reports_begin(&host);
    room = key = media = buttons = x = y = wheel = 0;
    presses = clicks = 0;
}

static void poll(int times, int takes)
{
    while (times-- > 0)
    {
        room = takes;
        reports_send();
    }
}

int main(void)
{
    begin();
    for (int i = 0; i < 5; i++)
        reports_tap(REPORT_KEY, KEY_PAGE_DOWN);
    reports_tap(REPORT_MEDIA, MEDIA_NEXT);
    poll(3, 0);
    CHECK(presses == 0);
    poll(12, 1);
    CHECK(presses == 6 && key == 0 && media == 0 && !reports_waiting());

    /* far too many: some are dropped, but none stays pressed */
    begin();
    for (int i = 0; i < 100; i++)
        reports_tap(REPORT_KEY, KEY_B);
    reports_hold(MOUSE_LEFT);
    reports_hold(0);
    poll(100, 1);
    CHECK(presses > 5 && key == 0 && buttons == 0 && clicks == 1);

    /* a long way, then a click there, then on */
    begin();
    reports_move(1000, -500);
    reports_tap(REPORT_BUTTONS, MOUSE_LEFT);
    poll(1, 1);
    reports_move(300, 0);
    poll(40, 1);
    CHECK(x == 1300 && y == -500 && clicks == 1 && buttons == 0);
    CHECK(clicked_at_x >= 1000);

    /* the button changes more often than fits */
    begin();
    for (int i = 0; i < 101; i++)
        reports_hold(i % 2 ? 0 : MOUSE_LEFT);
    poll(100, 1);
    CHECK(buttons == MOUSE_LEFT);
    reports_hold(0);
    poll(2, 1);
    CHECK(buttons == 0);

    /* a click while dragging doesn't let go */
    reports_hold(MOUSE_LEFT);
    reports_tap(REPORT_BUTTONS, MOUSE_RIGHT);
    poll(5, 1);
    CHECK(buttons == MOUSE_LEFT);
    printf("ok     clicker: reports to the computer\n");
    return 0;
}
