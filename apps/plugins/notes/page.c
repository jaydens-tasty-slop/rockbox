/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "page_internal.h"
#include "notes.h"
#include "page_row.h"
#include "wrap.h"

#define TICKED_FULLY  256
#define TICKING_TICKS (HZ / 4)
/* Ticked items stay in place while the user goes on ticking */
#define SETTLE_TICKS  (HZ * 9 / 10)
#define SETTLE_HZ     10
#define SLIDE_TICKS   (HZ / 4)
#define SLIDE_START   256
#define SCROLL_TICKS  (HZ / 6)
#define FLING_TICKS   HZ
#define FLING_MIN     80                /* px a second */
#define MOST_IN_VIEW  32
#define FOUND_TICKS   (HZ * 3 / 2)

struct rows page_rows;
static struct rect area;
static struct ui_anim scroll;           /* pixels above the area's top */
static int drag_from;
static bool reveals_hidden;
static struct ui_anim found;            /* while found_row is lit */
static int found_row;
static unsigned shown_version;          /* of the document */

/* ---- places ---- */

struct rect page_area(void)
{
    return area;
}

int page_row_top(int row)
{
    int top = 0;

    for (int i = 0; i < row; i++)
        top += row_height(&page_rows.list[i]);
    return top;
}

static int farthest_scroll(void)
{
    return MAX(page_row_top(page_rows.count) - area.h, 0);
}

int page_scroll(void)
{
    return ui_anim_value(&scroll);
}

static int clamp_scroll(int to)
{
    return ui_clamp(to, 0, farthest_scroll());
}

void page_scroll_to(int to)
{
    ui_anim_start(&scroll, 0, clamp_scroll(to), 0, UI_EASE_LINEAR);
}

void page_show_row(int row)
{
    int top = page_row_top(row);
    int bottom = top + row_height(&page_rows.list[row]);
    int to = MIN(MAX(scroll.to, bottom - area.h), top);

    if (area.h > 0 && clamp_scroll(to) != scroll.to)
        ui_anim_retarget(&scroll, clamp_scroll(to), SCROLL_TICKS);
}

/* ---- rows ---- */

int page_row_of(int target)
{
    int row = target >= ID_HANDLES ? target - ID_HANDLES : target - ID_ROWS;

    return row >= 0 && row < page_rows.count ? row : -1;
}

int page_focused_row(void)
{
    return page_row_of(ui_focus());
}

const struct row *page_row(int row)
{
    return &page_rows.list[row];
}

int page_row_count(void)
{
    return page_rows.count;
}

int page_hidden_items(void)
{
    return page_rows.hidden_items;
}

bool page_can_move(void)
{
    return note.access == NOTE_CAN_CHANGE || note.access == NOTE_OLD_ENCODING;
}

/* ---- rows that slide to a new place ---- */

/* Where the rows in view were, by name_of_row() as it is now */
static struct { int name, y; } places[MOST_IN_VIEW];
static int place_count;
static struct ui_anim slide;            /* from SLIDE_START to 0 */

/* Where a line that started at `offset` starts since the last change; -1:
 * that can't be said */
static int offset_now(int offset)
{
    struct change change = note.document.last_change;

    if (shown_version == note.document.version || offset < change.offset)
        return offset;
    if (offset >= change.offset + change.removed)
        return offset + change.added - change.removed;
    return -1;
}

/* Where a line starts now; the other rows, one of each type, by their type */
static int name_of_row(const struct row *row)
{
    return row_is_line(row) ? offset_now(row->offset) : -2 - (int)row->type;
}

static void remember_places(void)
{
    int y = -page_scroll();

    place_count = 0;
    for (int i = 0; i < page_rows.count && y < area.h; i++) {
        const struct row *row = &page_rows.list[i];
        if (y + row_height(row) > 0 && place_count < MOST_IN_VIEW) {
            places[place_count].name = name_of_row(row);
            places[place_count++].y = y;
        }
        y += row_height(row);
    }
}

static int slid_y(const struct row *row, int y)
{
    int left = ui_anim_value(&slide), name = name_of_row(row);

    if (!left)
        return y;
    for (int i = 0; i < place_count; i++)
        if (places[i].name == name)
            return y + (places[i].y - y) * left / SLIDE_START;
    return y;
}

/* ---- ticking ---- */

static struct ui_anim ticking;          /* of the item ticked last */
static int ticking_offset;
static bool is_settling;
static long settle_at;

bool page_tick_item(int row, bool ticked)
{
    int offset = page_rows.list[row].offset, before = note.document.size;

    if (!document_set_ticked(&note.document, offset, ticked))
        return false;
    rows_shift(&page_rows, offset, note.document.size - before);
    shown_version = note.document.version;
    ticking_offset = offset;
    ui_anim_start(&ticking, ticked ? 0 : TICKED_FULLY,
                  ticked ? TICKED_FULLY : 0, TICKING_TICKS, UI_EASE_OUT);
    is_settling = true;
    settle_at = *rb->current_tick + SETTLE_TICKS;
    ui_set_tick_rate(SETTLE_HZ);
    return true;
}

void page_tick(void)
{
    if (page_is_moving()) {
        move_tick();
        return;
    }
    if (is_settling && TIME_AFTER(*rb->current_tick, settle_at))
        page_update(-1);
    if (!is_settling)
        ui_set_tick_rate(0);
}

/* ---- laying out ---- */

static struct rows_options options(void)
{
    char title[2];
    struct rows_options wanted = {
        .ticked = notes_ticked_place(), .measure = row_measure,
        .without_headings = note.document.format == FORMAT_SHOPPER &&
                            !document_view(&note.document).categories,
        .title = -1,
    };

    if (wanted.ticked == TICKED_HIDE && reveals_hidden)
        wanted.ticked = TICKED_SINK;
    /* the title bar has it, if it has room for it */
    if (note.part == 0 && note_title_fits())
        wanted.title = document_title(&note.document, title, sizeof(title));
    return wanted;
}

static void add_other_rows(void)
{
    if (notes_ticked_place() == TICKED_HIDE && reveals_hidden)
        rows_add(&page_rows, ROW_HIDDEN);
    if (note.part < note.parts - 1)
        rows_add(&page_rows, ROW_LATER);
    if (note.part > 0)
        rows_add(&page_rows, ROW_EARLIER);
    if (!UI_TOUCH && page_can_move())
        rows_add(&page_rows, ROW_ADD);
}

static void lay_out(void)
{
    struct rows_options wanted = options();

    rows_build(&page_rows, &note.document, &wanted);
    add_other_rows();
    shown_version = note.document.version;
    is_settling = false;
}

/* The next row in that direction that can have the focus, or -1 */
static int row_beside(int row, int step)
{
    do
        row += step;
    while (row >= 0 && row < page_rows.count &&
           page_rows.list[row].type == ROW_BLANK);
    return row < page_rows.count ? row : -1;
}

static bool is_ticked(const struct row *row)
{
    return row->type == ROW_ITEM &&
           document_line(&note.document, row->offset).is_ticked;
}

static int find_type(enum row_type type)
{
    for (int i = 0; i < page_rows.count; i++)
        if (page_rows.list[i].type == type)
            return i;
    return -1;
}

/* The row for the focus that was on row `row_before`, whose line starts at
 * `offset` now (-1: it is gone). An item that was ticked and sank leaves the
 * focus to the one that takes its place. */
static int focus_after(int row_before, enum row_type type, int offset,
                       bool was_settling)
{
    bool was_line = type <= ROW_BLANK;
    int row = was_line ? rows_find(&page_rows, offset) : find_type(type);
    bool sank = was_settling && row > row_before &&
                is_ticked(&page_rows.list[row]);

    if (row < 0 || sank)
        row = MIN(row_before, page_rows.count - 1);
    if (row >= 0 && page_rows.list[row].type == ROW_BLANK)
        row = row_beside(row, 1);
    return row;
}

static void set_focus(int row, bool shows)
{
    if (row < 0)
        return;
    ui_set_focus(ID_ROWS + row);
    if (shows || ui_is_focused(ID_ROWS + row))
        page_show_row(row);
}

void page_update(int show)
{
    int focused = page_focused_row(), offset = -1;
    enum row_type type = ROW_ITEM;
    bool was_settling = is_settling;

    if (focused >= 0) {
        type = page_rows.list[focused].type;
        offset = offset_now(page_rows.list[focused].offset);
    }
    remember_places();
    lay_out();
    if (show >= 0 && rows_find(&page_rows, show) >= 0)
        set_focus(rows_find(&page_rows, show), true);
    else if (focused >= 0)
        set_focus(focus_after(focused, type, offset, was_settling), false);
    if (scroll.to > farthest_scroll())
        page_scroll_to(farthest_scroll());
    ui_anim_start(&slide, SLIDE_START, 0, SLIDE_TICKS, UI_EASE_OUT);
    ui_redraw();
}

int page_settle(int row)
{
    int offset = page_rows.list[row].offset;

    if (!is_settling)
        return row;
    page_update(-1);
    return MAX(rows_find(&page_rows, offset), 0);
}

void page_reveal_hidden(bool reveal)
{
    reveals_hidden = reveal;
    page_update(-1);
}

void page_open(struct row *memory, int capacity)
{
    page_rows = (struct rows){ .list = memory, .capacity = capacity };
    reveals_hidden = false;
    wrap_load_font();
    row_use_page_width(ui_screen_area().w);
    page_move_cancel();
    lay_out();
    page_scroll_to(0);
    slide = ticking = found = (struct ui_anim){ 0 };
}

void page_focus_first(void)
{
    ui_set_focus(ID_ROWS + MAX(row_beside(-1, 1), 0));
}

void page_mark_found(int row)
{
    found_row = row;
    ui_anim_start(&found, 1, 0, FOUND_TICKS, UI_EASE_LINEAR);
}

/* ---- drawing ---- */

static int ticked_now(const struct row *row)
{
    if (ui_anim_running(&ticking) && row->offset == ticking_offset)
        return ui_anim_value(&ticking);
    return is_ticked(row) ? TICKED_FULLY : 0;
}

static void draw_row(int index, struct rect r)
{
    const struct row *row = &page_rows.list[index];
    int id = ID_ROWS + index;
    struct row_look look = {
        .is_focused = ui_is_focused(id),
        .is_pressed = ui_is_pressed(id) ||
                      (ui_anim_running(&found) && found_row == index),
        .is_moving = page_moved_row() == index, .ticked = ticked_now(row),
    };
    struct rect handle = row_handle(r, row);

    if (row->type != ROW_BLANK && !page_is_moving())
        ui_target(rect_intersection(r, area), id);
    if (!rect_is_empty(handle) && !page_is_moving())
        ui_target(rect_intersection(handle, area), ID_HANDLES + index);
    row_draw(r, row, &look);
    if (ui_anim_running(&ticking) && row->type == ROW_ITEM &&
        row->offset == ticking_offset)
        ui_animate(rect_intersection(r, area));
}

/* The one that is moved comes last, above the others */
static void draw_rows(void)
{
    int top = -page_scroll(), moved_row = page_moved_row();
    struct rect moved = { 0, 0, 0, 0 };

    for (int i = 0; i < page_rows.count; i++) {
        const struct row *row = &page_rows.list[i];
        int height = row_height(row);
        int y = move_shifted_top(i, slid_y(row, top));
        struct rect r = { area.x, area.y + y, area.w, height };
        if (i == moved_row)
            moved = r;
        else if (y < area.h && y + height > 0)
            draw_row(i, r);
        top += height;
    }
    if (moved_row >= 0)
        draw_row(moved_row, moved);
}

static void draw_scrollbar(void)
{
    int content = page_row_top(page_rows.count);

    if (content <= area.h)
        return;
    int length = MAX(area.h * area.h / content, 12);
    int top = (area.h - length) * page_scroll() / farthest_scroll();
    struct rect edge = { 0, area.y, LCD_WIDTH, area.h };

    edge = rect_cut_right(&edge, UI_SMALL ? 2 : 5);
    ui_fill((struct rect){ edge.x, area.y + top, 2, length },
            ui_colors.outline);
}

/* A focused row keeps the focus while it isn't in view */
static void keep_focus(void)
{
    int row = page_focused_row();
    int top = row < 0 ? 0 : page_row_top(row) - page_scroll();

    if (row >= 0 && (page_is_moving() || top >= area.h ||
                     top + row_height(&page_rows.list[row]) <= 0))
        ui_target((struct rect){ LCD_WIDTH / 2, -LCD_HEIGHT, 1, 1 },
                  ID_ROWS + row);
}

void page_draw(struct rect r)
{
    struct rect moving = { 0, r.y, LCD_WIDTH, r.h };
    struct rect previous = ui_clip(moving);
    bool is_first_time = area.h != r.h;

    area = r;
    if (is_first_time && page_focused_row() >= 0 && scroll.to > 0)
        page_scroll_to(scroll.to);
    draw_rows();
    draw_scrollbar();
    ui_clip_restore(previous);
    keep_focus();
    if (ui_anim_running(&scroll) || ui_anim_running(&slide) ||
        ui_anim_running(&found))
        ui_animate(moving);
}

/* ---- events ---- */

/* A row that is higher than the screen is read before the focus leaves it */
static bool scroll_within_row(int row, int step)
{
    int top = page_row_top(row), bottom = top + row_height(page_row(row));
    int left = step > 0 ? bottom - (scroll.to + area.h) : scroll.to - top;
    int distance = MIN(left, area.h * 2 / 3);

    if (left <= 0)
        return false;
    ui_anim_retarget(&scroll, clamp_scroll(scroll.to + step * distance),
                     SCROLL_TICKS);
    return true;
}

static bool move_focus(const struct ui_event *event)
{
    int row = page_focused_row(), step = event->type == UI_KEY_UP ? -1 : 1;
    int next;

    if (row < 0 || !ui_is_focused(ui_focus()))
        return false;
    if (scroll_within_row(row, step))
        return true;
    next = row_beside(row, step);
    if (next < 0) {
        if (ui_focus_can_move(event->type) && UI_TOUCH)
            return false;               /* on to the buttons */
        if (event->repeat > 0)
            return true;                /* held: stop at the end */
        next = step > 0 ? row_beside(-1, 1) : row_beside(page_rows.count, -1);
    }
    if (next < 0)
        return true;
    ui_set_focus_only(ID_ROWS + next);
    page_show_row(next);
    return true;
}

static void fling(int velocity)
{
    int from = page_scroll();

    if (abs(velocity) >= FLING_MIN)
        ui_anim_start(&scroll, from, clamp_scroll(from - velocity / 3),
                      FLING_TICKS, UI_EASE_OUT);
}

static bool finger_scrolls(const struct ui_event *event)
{
    if (!rect_contains(area, event->start_x, event->start_y))
        return false;
    if (event->type == UI_TOUCH_DRAG)
        page_scroll_to(drag_from + event->start_y - event->y);
    else
        fling(event->velocity_y);
    ui_redraw_rect((struct rect){ 0, area.y, LCD_WIDTH, area.h });
    return true;
}

bool page_event(const struct ui_event *event)
{
    if (move_event(event))
        return true;
    switch (event->type) {
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        return move_focus(event);
    case UI_TOUCH_DOWN:
        if (rect_contains(area, event->x, event->y)) {
            /* a finger stops a moving page */
            page_scroll_to(page_scroll());
            drag_from = scroll.to;
        }
        return false;
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
        return finger_scrolls(event);
    default:
        return false;
    }
}
