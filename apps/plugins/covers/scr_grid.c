/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Many albums at once. */
#include "pages.h"
#include "maker.h"

#define COLUMNS   3
#define MOST_ROWS (PICTURE_UNITS / COLUMNS - 1)

static void draw_cell(struct rect r, int position, bool is_selected);
static struct cells cells = {
    .columns = COLUMNS, .gap = UI_SMALL ? 2 : 8, .left_goes_up = true,
    .draw_cell = draw_cell,
};
static int name_height;                 /* under each cover; 0: no names */
static struct album marked;             /* its name is under the grid */
static int marked_position = -1;

/* A frame just inside the cover, with a dark line to stand out from it */
static void draw_mark(struct rect cover)
{
    int thickness = UI_SMALL ? 2 : 3;

    ui_outline_round(cover, 0, thickness, ui_colors.accent);
    ui_outline_round(rect_inset(cover, thickness, thickness), 0, 1, 0x000000);
}

static void draw_cell(struct rect r, int position, bool is_selected)
{
    if (!ui_visible(r))
        return;
    int number = number_at(position);
    struct picture_view picture = picture_of(number, SMALL_SIDE);
    struct rect cover = rect_centered(r, SMALL_SIDE, SMALL_SIDE);

    cover.y = r.y + (r.h - SMALL_SIDE - name_height) / 2;
    draw_cover(cover, picture.blocks, picture.side,
               ui_is_pressed(position + 1) ? 30 : 0);
    if (is_selected)
        draw_mark(cover);
    if (name_height > 0) {
        struct rect name = { r.x, rect_bottom(cover), r.w, name_height };
        ui_text(name, picture_title(number, r.w), ui_colors.text_dim,
                UI_CENTER);
    }
}

static void want_pictures(void)
{
    struct picture_wish wishes[PICTURE_UNITS];
    int first = cells_first(&cells);
    int count = MIN(cells_in_view(&cells), PICTURE_UNITS);

    for (int i = 0; i < count; i++)
        wishes[i] = (struct picture_wish){ number_at(first + i), SMALL_SIDE };
    pictures_want(wishes, count);
}

static void grid_tick(void)
{
    maker_pause(ui_anim_running(&cells.list.scroll));
    want_pictures();
    if (pictures_load())
        ui_redraw_rect(cells.list.area);
    if (!UI_TOUCH && marked_position != cells.selected) {
        marked_position = cells.selected;
        album_read(number_at(marked_position), &marked);
        ui_redraw();
    }
}

static void grid_enter(void)
{
    pictures_arrange(0);
    cells.count = album_count();
    marked_position = -1;
    saved.opens_in_grid = true;
    cells_select(&cells, place());
}

/* With keys: the marked album's name, and its letter */
static void draw_name(struct rect r)
{
    enum album_order order = order_now();
    const struct album_mark *mark = album_marks(order) +
                                    album_mark_at(order, cells.selected);

    const char *label = mark_text(mark->label);

    r = ui_bar_inside_corners(r);
    ui_text(rect_cut_right(&r, ui_text_width(label) + ui_metrics.gap),
            label, ui_colors.accent, UI_RIGHT);
    ui_text(r, shown_title(marked.title), ui_colors.text, UI_LEFT);
}

/* How many rows with this under each cover: whole ones, and no more than
 * there is memory for, as one more is seen in part while it scrolls */
static int rows_in(int height, int below)
{
    int rows = height / (SMALL_SIDE + UI_SMALL + below);

    return ui_clamp(rows, 1, MOST_ROWS);
}

/* With a large font, rows of pictures are worth more than their names, and
 * than the hint that Select opens an album */
static void lay_out(struct rect *area)
{
    struct rect less = *area;

    ui_cut_key_hint(&less);
    name_height = UI_TOUCH && rows_in(area->h, ui_metrics.text) == MOST_ROWS
                  ? ui_metrics.text : 0;
    if (rows_in(less.h, name_height) == rows_in(area->h, name_height))
        ui_key_hint(area, ui_tr(UI_OPEN), NULL);
    cells.cell_height = area->h / rows_in(area->h, name_height);
}

static void grid_draw(void)
{
    static const ui_text_id titles[ORDER_COUNT] = {
        COVERS_BY_ARTIST, COVERS_BY_ALBUM, COVERS_BY_YEAR,
    };
    struct rect area = ui_screen_area();

    if (UI_TOUCH)
        ui_header_action(&area, ui_tr(titles[order_now()]), true,
                         UI_ICON_SEARCH, cells.count + 1);
    else {
        rect_cut_top(&area, ui_corner_rows() / 2);
        draw_name(rect_cut_top(&area, ui_metrics.text + 2));
    }
    lay_out(&area);
    if (UI_SMALL) {                     /* three just fit side by side */
        area.x = 0;
        area.w = LCD_WIDTH;
    }
    cells_draw(area, &cells);
}

static bool open_cell(int index)
{
    if (index == cells.count)
        letters_open();
    else {
        cells.selected = index;
        set_place(index);
        album_open(number_at(index));
    }
    return true;
}

static bool grid_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
        return open_cell(event->target - 1);
    if (event->type == UI_KEY_SELECT)
        return open_cell(cells.selected);
    if (cells_event(&cells, event)) {
        set_place(cells.selected);
        return true;
    }
    return menu_event(event);
}

const struct ui_screen grid_screen = {
    .name = "grid", .enter = grid_enter, .draw = grid_draw,
    .event = grid_event, .tick = grid_tick, .tick_hz = 25,
    .grid = true,
};
