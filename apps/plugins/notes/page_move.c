/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Moving a row: a finger drags it by its handle, or keys take it up and down.
 * The rows between make room; the note itself changes when it is dropped. */
#include "page_internal.h"
#include "notes.h"
#include "page_row.h"

#define STEP_TICKS      (HZ / 8)
#define STEP_DONE       256
#define DRAGGING_HZ     25
/* A finger this near the top or bottom scrolls, by so much a tick */
#define EDGE            (ui_metrics.row / 2)
#define EDGE_STEP       (ui_metrics.row / 5)

static struct {
    int row;                    /* -1: none is moved */
    int to;                     /* the row whose place it takes */
    int from;                   /* the row whose place it had before that */
    struct ui_anim step;        /* the rows on the way make room: 0..256 */
    bool by_finger;
    int grip;                   /* where in the row the finger is */
    int finger_y;               /* in the page's area */
} moving = { .row = -1 };

int page_moved_row(void)
{
    return moving.row;
}

bool page_is_moving(void)
{
    return moving.row >= 0;
}

/* ---- where rows are meanwhile ---- */

static int moved_height(void)
{
    return row_height(&page_rows.list[moving.row]);
}

/* How far a row makes way if the moved one is at `to` */
static int way_made(int row, int to)
{
    if (row > moving.row && row <= to)
        return -moved_height();
    if (row < moving.row && row >= to)
        return moved_height();
    return 0;
}

/* Where the moved row belongs if it is dropped at `to` */
static int top_at(int to)
{
    int top = page_row_top(to);

    return to > moving.row
           ? top + row_height(&page_rows.list[to]) - moved_height() : top;
}

static int between(int from, int to)
{
    return from + (to - from) * ui_anim_value(&moving.step) / STEP_DONE;
}

int move_shifted_top(int row, int top)
{
    if (moving.row < 0)
        return top;
    if (row != moving.row)
        return top + between(way_made(row, moving.from),
                             way_made(row, moving.to));
    if (moving.by_finger)
        return moving.finger_y - moving.grip;
    return between(top_at(moving.from), top_at(moving.to)) - page_scroll();
}

/* ---- starting and ending ---- */

void page_move_begin(int row)
{
    row = page_settle(row);
    moving.row = moving.to = moving.from = row;
    moving.by_finger = false;
    moving.step = (struct ui_anim){ .to = STEP_DONE };
    ui_redraw();
}

void page_move_cancel(void)
{
    moving.row = -1;
    ui_redraw();
}

static bool is_sunk(const struct row *row)
{
    return notes_ticked_place() == TICKED_SINK && row->type == ROW_ITEM &&
           document_line(&note.document, row->offset).is_ticked;
}

/* Sunk items aren't where they are in the file: the nearest row on the way
 * back that is says where the moved one goes */
static int row_to_go_beside(void)
{
    int step = moving.to > moving.row ? -1 : 1, row = moving.to;

    if (is_sunk(&page_rows.list[moving.row]))
        return row;
    while (row != moving.row && is_sunk(&page_rows.list[row]))
        row += step;
    return row;
}

void page_move_drop(void)
{
    struct document *document = &note.document;
    int row = moving.row, beside = row_to_go_beside();
    int start = page_rows.list[row].offset;
    int place = page_rows.list[beside].offset;

    moving.row = -1;
    if (beside == row) {
        page_update(-1);
        return;
    }
    if (beside > row)
        place = document_line(document, place).next;
    page_update(document_move(document, start, place));
    notes_changed();
}

/* ---- on the way ---- */

static bool can_be_passed(int row)
{
    return row >= 0 && row < page_rows.count &&
           row_is_line(&page_rows.list[row]);
}

static void set_target(int to)
{
    if (to == moving.to)
        return;
    moving.from = moving.to;
    moving.to = to;
    ui_anim_start(&moving.step, 0, STEP_DONE, STEP_TICKS, UI_EASE_OUT);
}

/* The number of the row that it has reached */
static void say_place(int row)
{
    char text[8];

    if (!ui_speaks())
        return;
    rb->snprintf(text, sizeof(text), "%d", row + 1);
    ui_say(text);
}

void page_move_step(int direction)
{
    int to = moving.to + direction;

    if (!can_be_passed(to))
        return;
    set_target(to);
    page_show_row(to);
    ui_redraw();
    say_place(to);
}

/* The row whose middle the dragged one has reached */
static void follow_finger(void)
{
    int middle = moving.finger_y - moving.grip + moved_height() / 2 +
                 page_scroll();
    int top = 0, to = moving.row;

    for (int i = 0; i < page_rows.count && can_be_passed(i); i++) {
        int height = row_height(&page_rows.list[i]);
        if (middle >= top)
            to = i;
        top += height;
    }
    set_target(to);
}

void move_tick(void)
{
    int height = page_area().h, scroll = page_scroll();

    if (!moving.by_finger)
        return;
    if (moving.finger_y < EDGE)
        page_scroll_to(scroll - EDGE_STEP);
    else if (moving.finger_y > height - EDGE)
        page_scroll_to(scroll + EDGE_STEP);
    if (page_scroll() == scroll)
        return;
    follow_finger();
    ui_redraw();
}

/* ---- the finger ---- */

static void take_handle(const struct ui_event *event)
{
    static int pressed_handle;
    int row, top;

    if (event->type == UI_TOUCH_DOWN)
        pressed_handle = event->target >= ID_HANDLES ? event->target : 0;
    if (event->type != UI_TOUCH_DRAG || !pressed_handle || page_is_moving())
        return;
    row = page_row_of(pressed_handle);
    pressed_handle = 0;
    if (row < 0 || note.access != NOTE_CAN_CHANGE)
        return;
    top = page_row_top(row) - page_scroll();
    page_move_begin(row);
    moving.by_finger = true;
    moving.grip = event->start_y - page_area().y - top;
    ui_set_tick_rate(DRAGGING_HZ);
}

bool move_event(const struct ui_event *event)
{
    take_handle(event);
    if (!page_is_moving() || !moving.by_finger)
        return false;
    if (event->type == UI_TOUCH_DRAG) {
        moving.finger_y = event->y - page_area().y;
        follow_finger();
        return true;
    }
    if (event->type == UI_TOUCH_UP) {
        page_move_drop();
        return true;
    }
    return false;
}
