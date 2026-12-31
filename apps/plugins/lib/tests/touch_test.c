/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A finger, the core's queue of its events, and a plugin that is slow to draw:
 * a tap stays a tap, and a finger that rests long is a long press */
#include "../../testing/check.h"
#include "../touch_edges.h"

#define X 200
#define Y 100
#define REPORT_TICKS 4          /* the button driver's REPEAT_INTERVAL_TOUCH */

/* ---- the core: its clock and its queue, as button_queue_try_post() ---- */

static volatile long tick;
static long queue[32];
static int waiting;

static void post(long button)
{
    if (waiting > 0 && queue[0] == button)
        memmove(queue, queue + 1, --waiting * sizeof(queue[0]));
    queue[waiting++] = button;
}

static intptr_t point(void) { return (intptr_t)X << 16 | Y; }
static int count_waiting(void) { return waiting; }

static const struct plugin_api api = {
    .current_tick = &tick,
    .button_get_data = point,
    .button_queue_count = count_waiting,
    .gesture_reset = gesture_reset,
    .gesture_process = gesture_process,
    .gesture_get_event_in_vp = gesture_get_event_in_vp,
    .gesture_vel_reset = gesture_vel_reset,
    .gesture_vel_process = gesture_vel_process,
};
const struct plugin_api *rb = &api;

/* ---- the finger: down and up in turns, at these ticks ---- */

static const long *turns;
static int turn_count;

static void a_tick_passes(void)
{
    static long touched;
    int turn = 0;

    tick++;
    while (turn < turn_count && turns[turn] <= tick)
        turn++;
    if (turn > 0 && turns[turn - 1] == tick) {
        post(turn % 2 ? BUTTON_TOUCHSCREEN : BUTTON_TOUCHSCREEN | BUTTON_REL);
        touched = tick;
    } else if (turn % 2 && (tick - touched) % REPORT_TICKS == 0)
        post(BUTTON_TOUCHSCREEN | BUTTON_REPEAT);
}

/* ---- the plugin: it draws after every event, the first times slowly ---- */

struct seen { int taps, long_presses; };

static struct seen play(const long *at, int count, const int *draws,
                        int draw_count)
{
    struct touch_edges edges;
    struct seen seen = { 0, 0 };
    int drawn = 0;

    touch_edges_reset(&edges);

    turns = at;
    turn_count = count;
    tick = waiting = 0;
    while (tick < 600) {
        struct gesture_event gesture;
        bool landed;

        if (waiting == 0) {
            a_tick_passes();
            continue;
        }
        long button = queue[0];
        memmove(queue, queue + 1, --waiting * sizeof(queue[0]));
        if (touch_edges_feed(&edges, button, &gesture, &landed)) {
            seen.taps += gesture.id == GESTURE_TAP;
            seen.long_presses += gesture.id == GESTURE_LONG_PRESS;
        }
        for (int ticks = drawn < draw_count ? draws[drawn] : 1; ticks > 0;
             ticks--)
            a_tick_passes();
        drawn++;
    }
    return seen;
}
#define PLAY(at, draws) play(at, ARRAYLEN(at), draws, ARRAYLEN(draws))

/* Whatever the redraws take, a short touch, or two of them, is not a long
 * press, and something comes of it */
static void short_touches_are_taps(void)
{
    for (int first = 1; first <= 90; first++)
        for (int second = 1; second <= 60; second++) {
            const int draws[] = { first, second, second };
            const long once[] = { 10, 18 };
            const long twice[] = { 10, 18, 30, 38 };
            struct seen seen = PLAY(once, draws);

            CHECK(seen.taps == 1 && seen.long_presses == 0);
            seen = PLAY(twice, draws);
            CHECK(seen.taps >= 1 && seen.long_presses == 0);
        }
}

/* A finger that stays is one, also under a plugin that is always slow */
static void a_resting_finger_presses_long(void)
{
    for (int draw = 1; draw <= 30; draw++) {
        int draws[600];
        const long at[] = { 10, 200 };

        for (int i = 0; i < (int)ARRAYLEN(draws); i++)
            draws[i] = draw;
        struct seen seen = PLAY(at, draws);
        CHECK_NUMBER(seen.long_presses, 1);
        CHECK_NUMBER(seen.taps, 0);
    }
}

int main(void)
{
    short_touches_are_taps();
    a_resting_finger_presses_long();
    return check_result();
}
