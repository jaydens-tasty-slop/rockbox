/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The table: all of it small at the top, and a part of it large. */
#include "app.h"

enum {
    COLUMNS = 18,
    PERIODS = 7,
    ROWS = PERIODS + 2,         /* the lanthanides and actinides below */
    FIRST_F_COLUMN = 2,         /* theirs, and where the table leaves them out */
};

/* Targets of the table; an element's is its number */
enum { ID_LANTHANIDES = ELEMENT_COUNT + 1, ID_ACTINIDES, ID_FIND };

int current_element = 1;

struct place { int column, row; };

static struct rect overview, view;      /* the whole table, and a part large */
static struct ui_anim pan_x, pan_y;     /* the view's place in the large one */
static int pan_from_x, pan_from_y;      /* where a drag began */

static struct place place_of(int number)
{
    int period = period_of(number);
    struct place place = { group_of(number) - 1, period - 1 };

    if (is_f_series(number)) {
        place.column = place_in_period(number) - 1;
        place.row = PERIODS + period - 6;
    }
    return place;
}

/* 0: nothing is there */
static int element_at(int column, int row)
{
    for (int number = 1; number <= ELEMENT_COUNT; number++) {
        struct place place = place_of(number);
        if (place.column == column && place.row == row)
            return number;
    }
    return 0;
}

/* A table with cells of this size, from the top left of `table` */
static struct rect cell_in(struct rect table, struct place place)
{
    int width = table.w / COLUMNS;
    int height = table.h * 2 / (ROWS * 2 + 1);
    int below = place.row >= PERIODS ? height / 2 : 0;

    return (struct rect){ table.x + place.column * width,
                          table.y + place.row * height + below,
                          width, height };
}

static int height_of_table(int cell_height)
{
    return cell_height * ROWS + (cell_height + 1) / 2;
}

/* The large table, of which the view shows a part */
static struct rect large_table(int x, int y)
{
    int columns = ui_has_few_lines() ? 4 : 5, rows = ui_has_few_lines() ? 2 : 3;

    if (UI_TIGHT_TOUCH) {               /* as many as a finger tells apart */
        columns = ui_clamp(view.w / ui_metrics.target, 1, columns);
        rows = ui_clamp(view.h / ui_metrics.target, 1, rows);
    }
    int cell_width = view.w / columns;
    int cell_height = MIN(cell_width, view.h / rows);

    return (struct rect){ view.x - x, view.y - y, cell_width * COLUMNS,
                          height_of_table(cell_height) };
}

static void lay_out_table(void)
{
    struct rect area = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect first_row;
    int cell_width;

    rect_cut_top(&area, ui_metrics.header + ui_metrics.gap / 2);
    first_row = (struct rect){ 0, area.y, LCD_WIDTH, 1 };
    cell_width = ui_inside_corners(first_row, 0).w / COLUMNS;
    rect_cut_bottom(&area, UI_TOUCH || ui_has_few_lines()
                           ? ui_metrics.margin : ui_metrics.hint);
    overview = rect_cut_top(&area, height_of_table(cell_width * 3 / 4));
    overview = rect_centered(overview, cell_width * COLUMNS, overview.h);
    rect_cut_top(&area, ui_metrics.gap);
    view = ui_inside_corners(area, 0);
}

/* What moves with a pan; the frame lies just outside the overview */
static struct rect pan_area(void)
{
    return rect_union(rect_inset(overview, -2, -2), view);
}

static int clamp_pan(int pan, int table_size, int view_size)
{
    return ui_clamp(pan, 0, table_size - view_size);
}

static void pan_to(int x, int y, int ticks)
{
    struct rect table = large_table(0, 0);

    x = clamp_pan(x, table.w, view.w);
    y = clamp_pan(y, table.h, view.h);
    ui_anim_start(&pan_x, ui_anim_value(&pan_x), x, ticks, UI_EASE_OUT);
    ui_anim_start(&pan_y, ui_anim_value(&pan_y), y, ticks, UI_EASE_OUT);
    ui_redraw_rect(pan_area());
}

static void pan_to_element(int number, int ticks)
{
    struct rect cell = cell_in(large_table(view.x, view.y), place_of(number));

    pan_to(rect_mid_x(cell) - view.w / 2, rect_mid_y(cell) - view.h / 2,
           ticks);
}

/* What is under this point of the overview comes to the middle of the view */
static void pan_to_overview_point(int x, int y, int ticks)
{
    struct rect table = large_table(0, 0);

    pan_to((x - overview.x) * table.w / overview.w - view.w / 2,
           (y - overview.y) * table.h / overview.h - view.h / 2, ticks);
}

static void draw_overview(struct rect table)
{
    struct rect frame;

    for (int number = 1; number <= ELEMENT_COUNT; number++) {
        struct rect cell = cell_in(overview, place_of(number));

        cell.w--;
        cell.h--;
        ui_fill(cell, ui_is_focused(number)
                      ? ui_colors.text
                      : swatch_of(category_of(number)));
    }
    frame.x = overview.x + (view.x - table.x) * overview.w / table.w;
    frame.y = overview.y + (view.y - table.y) * overview.h / table.h;
    frame.w = view.w * overview.w / table.w;
    frame.h = view.h * overview.h / table.h;
    ui_outline_round(rect_inset(frame, -1, -1), 2, UI_SMALL ? 1 : 2,
                     ui_colors.text);
}

/* A cell the finger or the focus is on; the colours come from *fill */
static void draw_cell_surface(struct rect cell, int id, ui_color *fill,
                              ui_color *text)
{
    struct rect in_view = rect_intersection(cell, view);

    /* A narrow rest of a cell would be widened over its neighbour: taps on
     * it are found by place */
    if (in_view.w * 2 >= cell.w && in_view.h * 2 >= cell.h)
        ui_target(in_view, id);
    if (ui_is_focused(id)) {
        *fill = ui_colors.text;
        *text = ui_colors.background;
    } else if (ui_is_pressed(id))
        *fill = ui_mix(*fill, ui_colors.text, 30);
    ui_fill_round(rect_inset(cell, 1, 1), UI_SMALL ? 2 : 6, *fill);
}

static void draw_element_cell(struct rect cell, int number)
{
    char text[12];
    ui_color fill = tint_of(category_of(number));
    ui_color ink = ui_colors.text;

    draw_cell_surface(cell, number, &fill, &ink);
    cell = rect_inset(cell, UI_SMALL ? 2 : 5, UI_SMALL ? 2 : 5);
    rb->snprintf(text, sizeof(text), "%d", number);
    if (!ui_has_few_lines())            /* the title has the number */
        ui_digits(rect_cut_top(&cell, UI_SMALL ? 8 : 9), text, ink, UI_LEFT);
    get_fact(number, SYMBOL, text, sizeof(text));
    ui_text(cell, text, ink, UI_CENTER);
}

/* Where a series from below belongs: a tap goes there */
static void draw_series_cell(struct rect cell, int id)
{
    enum category category = id == ID_LANTHANIDES ? LANTHANIDE : ACTINIDE;
    ui_color fill = ui_colors.surface;
    ui_color ink = ui_mix(ui_colors.text, category_color(category), 50);

    draw_cell_surface(cell, id, &fill, &ink);
    ui_icon(rect_centered(cell, cell.w / 2, cell.w / 2), UI_ICON_DOWN, ink);
}

/* The same in all languages: the numbers go up to the right */
static void draw_view(struct rect table)
{
    struct rect previous = ui_clip(view);
    bool mirrored = ui_mirror_pause();

    for (int number = 1; number <= ELEMENT_COUNT; number++) {
        struct rect cell = cell_in(table, place_of(number));
        if (rect_overlaps(cell, view))
            draw_element_cell(cell, number);
    }
    for (int i = 0; i < 2; i++) {
        struct place place = { FIRST_F_COLUMN, PERIODS - 2 + i };
        struct rect cell = cell_in(table, place);
        if (rect_overlaps(cell, view))
            draw_series_cell(cell, ID_LANTHANIDES + i);
    }
    ui_mirror_resume(mirrored);
    ui_clip_restore(previous);
}

static void table_draw(void)
{
    struct rect area = ui_screen_area();
    struct rect table = large_table(ui_anim_value(&pan_x),
                                    ui_anim_value(&pan_y));
    char title[48];

    if (!UI_TOUCH)
        rb->snprintf(title, sizeof(title), "%d %s", current_element,
                     name_of(current_element));
    ui_header_action(&area, UI_TOUCH ? ui_tr(PERIODIC_ELEMENTS) : title, true,
                     UI_ICON_SEARCH, ID_FIND);
    ui_key_hint_if_room(&area, ui_tr(UI_OPEN));
    draw_overview(table);
    draw_view(table);
    if (ui_anim_running(&pan_x) || ui_anim_running(&pan_y)) {
        /* the focus stays on a cell that is on its way into view */
        if (ui_focus() == current_element)
            ui_target((struct rect){ rect_mid_x(view), rect_mid_y(view), 0, 0 },
                      current_element);
        ui_animate(pan_area());
    }
}

static void table_enter(void)
{
    share_colors();
    lay_out_table();
    ui_set_focus(current_element);
    pan_to_element(current_element, 0);
}

/* Left and Right follow the numbers; Up and Down stay in the column */
static int element_beside(int number, enum ui_event_type key)
{
    struct place place = place_of(number);
    int step = key == UI_KEY_LEFT || key == UI_KEY_UP ? -1 : 1;

    if (key == UI_KEY_LEFT || key == UI_KEY_RIGHT)
        return neighbour(number, step);
    do {
        place.row = (place.row + step + ROWS) % ROWS;
        number = element_at(place.column, place.row);
    } while (!number);
    return number;
}

static void move_focus(enum ui_event_type key)
{
    int from = ui_focus() >= 1 && ui_focus() <= ELEMENT_COUNT ? ui_focus()
                                                              : current_element;

    current_element = element_beside(from, key);
    ui_set_focus(current_element);
    pan_to_element(current_element, HZ / 5);
    ui_redraw();                        /* the title too */
}

static void table_activate(int id)
{
    if (id == ID_FIND)
        open_find();
    else if (id == ID_LANTHANIDES || id == ID_ACTINIDES)
        pan_to_element(id == ID_LANTHANIDES ? 57 : 89, HZ / 3);
    else
        open_card(id);
}

/* A tap that found no target: the overview, or a cell at the view's edge */
static void table_tap(int x, int y)
{
    struct rect table = large_table(ui_anim_value(&pan_x),
                                    ui_anim_value(&pan_y));

    if (rect_contains(overview, x, y)) {
        pan_to_overview_point(x, y, HZ / 4);
        return;
    }
    for (int number = 1; number <= ELEMENT_COUNT; number++)
        if (rect_contains(view, x, y) &&
            rect_contains(cell_in(table, place_of(number)), x, y)) {
            open_card(number);
            return;
        }
}

static bool table_touch(const struct ui_event *event)
{
    enum { FLING_MIN = 80 };            /* px a second */
    int x = ui_anim_value(&pan_x), y = ui_anim_value(&pan_y);
    bool on_view = rect_contains(view, event->start_x, event->start_y);
    bool on_overview = rect_contains(overview, event->start_x,
                                     event->start_y);

    switch (event->type) {
    case UI_TOUCH_DOWN:
        pan_from_x = x;
        pan_from_y = y;
        if (on_view)
            pan_to(x, y, 0);            /* a finger stops it */
        return on_view;
    case UI_TOUCH_DRAG:
        if (on_view)
            pan_to(pan_from_x + event->start_x - event->x,
                   pan_from_y + event->start_y - event->y, 0);
        else if (on_overview)
            pan_to_overview_point(event->x, event->y, 0);
        return on_view || on_overview;
    case UI_TOUCH_UP:
        if (on_view && MAX(abs(event->velocity_x),
                           abs(event->velocity_y)) >= FLING_MIN)
            pan_to(x - event->velocity_x / 3, y - event->velocity_y / 3, HZ);
        return on_view;
    default:
        return false;
    }
}

static bool table_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        table_activate(event->target);
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        move_focus(event->type);
        return true;
    case UI_KEY_MENU:
        table_menu();
        return true;
    case UI_TOUCH_TAP:
        table_tap(event->x, event->y);
        return true;
    default:
        return table_touch(event);
    }
}

/* From the left edge too while there is more of the table there */
static bool table_owns_drag(int x, int y)
{
    return x >= UI_BACK_EDGE && ui_anim_value(&pan_x) > 0 &&
           rect_contains(view, x, y);
}

const struct ui_screen table_screen = {
    .name = "table", .enter = table_enter, .draw = table_draw,
    .event = table_event, .owns_drag = table_owns_drag,
    .grid = true,                       /* Left moves; held, it leaves */
};
