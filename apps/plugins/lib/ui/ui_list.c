/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"

#define SCROLL_TICKS (HZ / 6)           /* to bring the focus into view */
#define FLING_TICKS  HZ
#define FLING_MIN    80                 /* px a second */
#define AT_REST_PX   2                  /* a fling's last ones take 1/8 s or
                                         * more: it looks at rest by then */
#define SCROLLBAR_ROOM 4

/* Set by a row whose texts don't fit in one line */
static bool is_second_line_wanted, is_in_list;

static int row_height(const struct ui_list *list)
{
    if (list->row_height)
        return list->row_height;
    return ui_metrics.row + (list->is_tall ? ui_metrics.text : 0);
}

static int farthest_scroll(const struct ui_list *list)
{
    return MAX(list->count * row_height(list) - list->area.h, 0);
}

static int clamp_scroll(const struct ui_list *list, int scroll)
{
    return ui_clamp(scroll, 0, farthest_scroll(list));
}

static void set_scroll(struct ui_list *list, int scroll)
{
    ui_anim_start(&list->scroll, 0, clamp_scroll(list, scroll), 0,
                  UI_EASE_LINEAR);
}

/* The least scroll that shows the row, from where the list is going */
static int scroll_to_show(const struct ui_list *list, int index)
{
    int top = index * row_height(list);
    int bottom = top + row_height(list);

    return clamp_scroll(list, ui_clamp(list->scroll.to, bottom - list->area.h,
                                       top));
}

void ui_list_show(struct ui_list *list, int index)
{
    int scroll = scroll_to_show(list, index);

    if (scroll != list->scroll.to)
        ui_anim_retarget(&list->scroll, scroll, SCROLL_TICKS);
}

/* ---- drawing ---- */

static void draw_scrollbar(const struct ui_list *list, int scroll)
{
    int content = list->count * row_height(list);
    struct rect area = list->area;

    if (content <= area.h)
        return;
    int length = MAX(area.h * area.h / content, 12);
    int top = (area.h - length) * scroll / farthest_scroll(list);
    area = rect_cut_right(&area, 2);
    ui_fill((struct rect){ area.x, area.y + top, area.w, length },
            ui_colors.outline);
}

void ui_row_background(struct rect r, int id)
{
    int radius = ui_metrics.radius;

    if (ui_is_focused(id) || ui_is_pressed(id))
        ui_fill_round(r, radius, ui_colors.surface_high);
    r = rect_inset(r, 0, radius / 2);
    if (ui_is_focused(id))
        ui_fill(rect_cut_left(&r, 2), ui_colors.accent);
}

static void draw_row(const struct ui_list *list, struct rect r, int index)
{
    int id = list->first_id ? list->first_id + index : 0;
    struct rect touchable = rect_intersection(r, list->area);

    if (ui_not_needed_in_strip(r))
        return;
    ui_target(touchable, id);
    ui_row_background(r, id);
    list->draw_row(rect_inset(r, ui_metrics.gap, 0), index,
                   ui_is_focused(id));
}

/* A row keeps the focus when it isn't drawn: on its way into view, or
 * scrolled away by a finger */
static void keep_focus(const struct ui_list *list, int first, int last)
{
    int index = ui_focus() - list->first_id;
    int x = rect_mid_x(list->area);

    if (!list->first_id || index < 0 || index >= list->count)
        return;
    if (index < first)
        ui_target_out_of_view(x, list->area.y, ui_focus());
    else if (index > last)
        ui_target_out_of_view(x, rect_bottom(list->area), ui_focus());
}

/* Then all its rows are: they are of one height */
static void make_tall_if_wanted(struct ui_list *list, int first)
{
    if (is_second_line_wanted && !list->row_height && !list->is_tall) {
        list->is_tall = true;
        set_scroll(list, first * row_height(list));
        if (list->first_id)
            set_scroll(list, scroll_to_show(list, list->selected));
        ui_redraw_rect(list->area);
    }
}

#ifdef HAVE_PLUGIN_VSCROLL
/* ---- moving with the panel's own scroll ---- */

static struct {
    struct ui_list *list;               /* that the screen shows... */
    int scroll;                         /* ...scrolled so far */
    bool is_alone;                      /* nothing else is in its rows */
    bool is_watching;
    int first_new, end_new;             /* the rows with other texts */
} shown;

void ui_list_watch(bool on)
{
    shown.is_watching = on;
}

void ui_list_note_drawing(struct rect r)
{
    if (shown.is_watching && shown.is_alone && !ui_is_read() &&
        r.y < rect_bottom(shown.list->area) &&
        rect_bottom(r) > shown.list->area.y)
        shown.is_alone = false;
}

static bool is_switched_on(void)
{
#ifdef HAVE_LCD_VSCROLL_SWITCH
    return *rb->lcd_vscroll_way != 0;
#else
    return true;
#endif
}

/* The parts don't overlap, or they would be joined to one */
static void damage_moved(struct rect area, int dy)
{
    int height = row_height(shown.list);
    struct rect kept = area, rows;
    struct rect new = dy > 0 ? rect_cut_bottom(&kept, dy)
                             : rect_cut_top(&kept, -dy);

    ui_damage_add((struct rect){ 0, new.y, LCD_WIDTH, new.h });
    ui_damage_add(rect_cut_right(&kept, SCROLLBAR_ROOM));
    rows = kept;
    rows.y = area.y + shown.first_new * height - shown.scroll;
    rows.h = (shown.end_new - shown.first_new) * height;
    ui_damage_add(rect_intersection(rows, kept));
}

bool ui_list_move(struct rect moving)
{
    if (!shown.list || memcmp(&moving, &shown.list->area, sizeof(moving)))
        return false;
    int scroll = ui_anim_value(&shown.list->scroll);
    int dy = scroll - shown.scroll;
    bool can_move = is_switched_on() && shown.is_alone &&
                    abs(dy) < moving.h / 2 && !ui_damage_pending();

    /* it will be so after this frame, if drawing doesn't show otherwise */
    shown.is_alone = true;
    shown.scroll = scroll;
    if (can_move) {
        rb->lcd_vscroll(moving.y, moving.h, dy);
        ui_targets_begin();
        ui_targets_drawn(moving);       /* the list tells them all again */
        damage_moved(moving, dy);
    }
    shown.first_new = shown.end_new = 0;
    return can_move;
}

void ui_list_redraw_rows(struct ui_list *list, const int *rows, int count)
{
    if (list != shown.list) {
        ui_redraw();
        return;
    }
    for (int i = 0; i < count; i++) {
        bool is_first = shown.first_new == shown.end_new;

        shown.first_new = is_first ? rows[i] : MIN(shown.first_new, rows[i]);
        shown.end_new = is_first ? rows[i] + 1
                                 : MAX(shown.end_new, rows[i] + 1);
    }
    ui_animate(list->area);
}

static void note_shown(struct ui_list *list, int scroll)
{
    if (ui_is_read())
        return;                         /* nothing is drawn */
    if (shown.list != list || shown.scroll != scroll)
        shown.is_alone = false;         /* maybe only a part was drawn */
    shown.list = list;
    shown.scroll = scroll;
}

/* The finger has moved it, and nothing else has changed */
static void redraw_dragged(struct ui_list *list)
{
    ui_damage_is_all();
    ui_animate(list->area);
}
#else
#define note_shown(list, scroll) do { } while (0)
#define redraw_dragged(list) ui_redraw_rect((list)->area)
#endif

void ui_list(struct rect r, struct ui_list *list)
{
    bool first_time = list->area.h == 0;

    ui_list_watch(false);
    is_second_line_wanted = false;
    is_in_list = !list->row_height && !list->is_tall;

    list->area = r;
    if (first_time || list->scroll.to > farthest_scroll(list)) {
        list->selected = ui_clamp(list->selected, 0, MAX(list->count - 1, 0));
        set_scroll(list, scroll_to_show(list, list->selected));
    }
    if (ui_focus() == 0 && list->first_id)
        ui_set_focus(list->first_id + list->selected);

    int scroll = UI_SPEECH && ui_speech_reads() ? list->scroll.to
                                                : ui_anim_value(&list->scroll);
    int height = row_height(list);
    int first = scroll / height;
    int last = MIN((scroll + r.h - 1) / height, list->count - 1);
    struct rect rows = r;

    if (farthest_scroll(list) > 0)
        rect_cut_right(&rows, SCROLLBAR_ROOM);
    struct rect previous = ui_clip(r);
    for (int i = first; i <= last; i++)
        draw_row(list, (struct rect){ rows.x, r.y + i * height - scroll,
                                      rows.w, height }, i);
    is_in_list = false;
    draw_scrollbar(list, scroll);
    ui_clip_restore(previous);
    note_shown(list, scroll);
    ui_list_watch(true);
    keep_focus(list, first, last);
    make_tall_if_wanted(list, first);

    if (ui_anim_running(&list->scroll))
        ui_animate(r);
}

/* How much of the room the value gets: what the label leaves, or half. Where
 * ui_text() makes texts narrower, both are, as long as both then fit. */
static int value_width(int room, const char *label, const char *value)
{
    int label_width = ui_text_width(label), width = ui_text_width(value);

    if (ui_is_short_of_room() && label_width + width > room &&
        ui_text_least_width(label) + ui_text_least_width(value) <= room)
        return MAX(width * room / (label_width + width),
                   ui_text_least_width(value));
    return MIN(width, MAX(room - label_width, (room + ui_metrics.gap) / 2));
}

static bool needs_two_lines(int room, const char *label, const char *value)
{
    int width = ui_text_least_width(label);

    if (value)
        width += ui_metrics.gap + ui_text_least_width(value);
    return width > room;
}

void ui_text_pair(struct rect r, const char *left, ui_color left_color,
                  const char *right, ui_color right_color)
{
    struct rect left_area = r, right_area = r;

    if (ui_has_large_font() && needs_two_lines(r.w, left, right) &&
        r.h >= 2 * ui_metrics.text) {
        r = rect_centered(r, r.w, 2 * ui_metrics.text);
        left_area = rect_cut_top(&r, ui_metrics.text);
        right_area = r;
    } else if (ui_has_large_font()) {
        right_area = rect_cut_right(&left_area,
                                    value_width(r.w - ui_metrics.gap, left,
                                                right));
        rect_cut_right(&left_area, ui_metrics.gap);
    }
    ui_text(left_area, left, left_color, UI_LEFT);
    ui_text(right_area, right, right_color, UI_RIGHT);
}

/* The value under its label; without one, the rest of the label */
static void draw_two_lines(struct rect r, const char *label,
                           const char *value)
{
    if (value) {
        ui_text_pair(r, label, ui_colors.text, value, ui_colors.text_dim);
        return;
    }
    r = rect_centered(r, r.w, 2 * ui_metrics.text);
    r.h += ui_metrics.text;             /* for the distance of the lines */
    ui_text_wrapped(r, label, ui_colors.text, UI_LEFT);
}

void ui_list_row(struct rect r, enum ui_icon icon, const char *label,
                 const char *value)
{
    if (icon != UI_ICON_NONE &&
        !(ui_has_large_font() && needs_two_lines(r.w - ui_metrics.icon -
                                                 ui_metrics.gap, label,
                                                 value))) {
        ui_icon(rect_centered(rect_cut_left(&r, ui_metrics.icon),
                              ui_metrics.icon, ui_metrics.icon),
                icon, ui_colors.text_dim);
        rect_cut_left(&r, ui_metrics.gap);
    }
    if (ui_has_large_font() && needs_two_lines(r.w, label, value)) {
        if (r.h >= 2 * ui_metrics.text) {
            draw_two_lines(r, label, value);
            return;
        }
        is_second_line_wanted = true;
        if (is_in_list)
            return;                     /* it is drawn again at once */
    }
    if (value) {
        int width = value_width(r.w - ui_metrics.gap, label, value);
        ui_text(rect_cut_right(&r, width), value, ui_colors.text_dim,
                UI_RIGHT);
        rect_cut_right(&r, ui_metrics.gap);
    }
    ui_text(r, label, ui_colors.text, UI_LEFT);
}

/* ---- events ---- */

/* A list to read: a row at a time, then on to what is beyond the list */
static bool scroll_by_key(struct ui_list *list, enum ui_event_type direction)
{
    int step = direction == UI_KEY_UP ? -row_height(list) : row_height(list);
    int scroll = clamp_scroll(list, list->scroll.to + step);

    if (scroll == list->scroll.to)
        return false;
    ui_anim_retarget(&list->scroll, scroll, SCROLL_TICKS);
    ui_redraw_rect(list->area);
    return true;
}

static bool move_selection(struct ui_list *list, const struct ui_event *event)
{
    int index = ui_focus() - list->first_id;
    int step = event->type == UI_KEY_UP ? -1 : 1;

    if (!ui_focus_shown() || index < 0 || index >= list->count)
        return false;                   /* the focus is elsewhere */

    int next = index + step;
    if (next < 0 || next >= list->count) {
        if (ui_focus_can_move(event->type))
            return false;               /* on to what is beside the list */
        if (event->repeat > 0)
            return true;                /* held: stop at the end */
        next = next < 0 ? list->count - 1 : 0;
    }
    list->selected = next;
    ui_list_show(list, next);
    ui_set_focus(list->first_id + next);
    ui_redraw_rect(list->area);
    return true;
}

static void fling(struct ui_list *list, int velocity)
{
    int from = ui_anim_value(&list->scroll);
    int to = clamp_scroll(list, from - velocity / 3);

    if (abs(velocity) >= FLING_MIN)
        ui_anim_start(&list->scroll, from, to, FLING_TICKS, UI_EASE_OUT);
}

bool ui_list_event(struct ui_list *list, const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        return list->first_id ? move_selection(list, event)
                              : scroll_by_key(list, event->type);
    case UI_TOUCH_DOWN:
        if (rect_contains(list->area, event->x, event->y)) {
            int scroll = ui_anim_value(&list->scroll);

            /* a finger stops a moving list, and presses no row by that */
            if (abs(list->scroll.to - scroll) > AT_REST_PX)
                ui_set_pressed(0);
            set_scroll(list, scroll);
            list->drag_from = list->scroll.to;
        }
        return false;
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
        if (!rect_contains(list->area, event->start_x, event->start_y))
            return false;
        if (event->type == UI_TOUCH_DRAG)
            set_scroll(list, list->drag_from + event->start_y - event->y);
        else
            fling(list, event->velocity_y);
        redraw_dragged(list);
        return true;
    default:
        return false;
    }
}
