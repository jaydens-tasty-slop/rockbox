/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A finger on the puzzle as the mouse the games know.
 *
 * The game hears of it only once it is clear what the finger does: a tap is
 * a click; held still it is a click of the second button; moving it drags in
 * the games where things are dragged, and moves a magnified puzzle in the
 * others. On a puzzle whose squares are too small for a finger, a tap
 * magnifies it there. */
#include "touch.h"

#define HOLD_TIME (HZ * 4 / 10)
#define SCROLL_EDGE 24          /* px: a drag this near the edge of the area
                                 * moves the magnified puzzle along */
#define SCROLL_STEP 6           /* px a tick */

enum finger_does {
    NOTHING,                    /* not on the puzzle, or it has had its say */
    NOT_CLEAR_YET,
    DRAGS_IN_GAME,
    MOVES_PUZZLE,
};

static struct {
    enum finger_does does;
    int start_x, start_y;
    int x, y;                   /* where it is, or was */
    long since;                 /* the tick it landed */
    bool puzzle_redrawn;        /* with something being carried */
} finger;

static int last_tap_x = -1, last_tap_y;     /* in the puzzle, -1: none */

bool second_first;

static int first_button(void)
{
    return second_first ? RIGHT_BUTTON : LEFT_BUTTON;
}

static int second_button(void)
{
    return second_first ? LEFT_BUTTON : RIGHT_BUTTON;
}

static int drag_button(void)
{
    return game_input()->flags & GAME_DRAGS_SECOND ? RIGHT_BUTTON
                                                   : first_button();
}

/* `button`: a mouse button, a drag, or with this added a release */
#define RELEASE_OF  (LEFT_RELEASE - LEFT_BUTTON)

static void mouse(int x, int y, int button)
{
    send_to_game(x - board.puzzle.x, y - board.puzzle.y, button);
}

static void click(int x, int y, int button)
{
    last_tap_x = x - board.puzzle.x;
    last_tap_y = y - board.puzzle.y;
    mouse(x, y, button);
    mouse(x, y, button + RELEASE_OF);
}

void finger_tap_again(void)
{
    if (last_tap_x >= 0)
        click(board.puzzle.x + last_tap_x, board.puzzle.y + last_tap_y,
              first_button());
}

void finger_forget(void)
{
    finger.does = NOTHING;
    last_tap_x = -1;
}

/* ---- what the finger does ---- */

static bool lands(const struct ui_event *event)
{
    finger.does = NOTHING;
    if (event->target || !have_puzzle ||
        !rect_contains(board.area, event->x, event->y))
        return false;
    finger.does = NOT_CLEAR_YET;
    finger.start_x = finger.x = event->x;
    finger.start_y = finger.y = event->y;
    finger.since = *rb->current_tick;
    finger.puzzle_redrawn = false;
    return true;
}

static void start_dragging(int button)
{
    finger.does = DRAGS_IN_GAME;
    mouse(finger.start_x, finger.start_y, button);
}

static void starts_to_move(void)
{
    if (board_is_tiny())
        finger.does = NOTHING;
    else if (game_input()->flags & GAME_DRAGS)
        start_dragging(drag_button());
    else
        finger.does = board.magnified ? MOVES_PUZZLE : NOTHING;
}

static void moves(int x, int y)
{
    if (finger.does == NOT_CLEAR_YET)
        starts_to_move();
    if (finger.does == DRAGS_IN_GAME)
        mouse(x, y, LEFT_DRAG);         /* of whichever button is down */
    else if (finger.does == MOVES_PUZZLE &&
             board_move(x - finger.x, y - finger.y))
        ui_redraw_rect(board.area);
    finger.x = x;
    finger.y = y;
}

static void lifts(void)
{
    if (finger.does == DRAGS_IN_GAME) {
        mouse(finger.x, finger.y, LEFT_RELEASE);
        /* what it carried may still be there from before the redraw */
        if (finger.puzzle_redrawn)
            ui_redraw_rect(board.area);
    }
    finger.does = NOTHING;
}

static void taps(void)
{
    if (finger.does != NOT_CLEAR_YET)
        return;
    finger.does = NOTHING;
    if (board_is_tiny()) {
        board_magnify(finger.x, finger.y);
        ui_redraw();
    } else
        click(finger.start_x, finger.start_y, first_button());
}

static void is_held(void)
{
    if (board_is_tiny())
        return;                         /* lifting it magnifies */
    if (!game_input()->second)
        return;
    if (game_input()->flags & GAME_DRAGS)
        start_dragging(second_button());
    else {
        click(finger.start_x, finger.start_y, second_button());
        finger.does = NOTHING;
    }
}

bool finger_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        return lands(event);
    case UI_TOUCH_DRAG:
        moves(event->x, event->y);
        break;
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        if (finger.does == NOT_CLEAR_YET)
            taps();
        else
            lifts();
        break;
    default:
        return false;
    }
    return true;
}

/* ---- time ---- */

bool finger_wants_ticks(void)
{
    return finger.does == NOT_CLEAR_YET ||
           (finger.does == DRAGS_IN_GAME && board.magnified);
}

static int scroll_towards(int at, int start, int end)
{
    return at < start + SCROLL_EDGE ? SCROLL_STEP
         : at >= end - SCROLL_EDGE ? -SCROLL_STEP : 0;
}

/* Something is carried to the edge of a magnified puzzle: show what is
 * beyond */
static void scroll_at_edge(void)
{
    struct rect area = board.area;

    if (board_move(scroll_towards(finger.x, area.x, rect_right(area)),
                   scroll_towards(finger.y, area.y, rect_bottom(area)))) {
        mouse(finger.x, finger.y, LEFT_DRAG);
        ui_redraw_rect(area);
    }
}

void finger_tick(void)
{
    if (finger.does == NOT_CLEAR_YET &&
        !TIME_BEFORE(*rb->current_tick, finger.since + HOLD_TIME))
        is_held();
    else if (finger.does == DRAGS_IN_GAME && board.magnified)
        scroll_at_edge();
}

void finger_puzzle_redrawn(void)
{
    finger.puzzle_redrawn = finger.does == DRAGS_IN_GAME;
}
