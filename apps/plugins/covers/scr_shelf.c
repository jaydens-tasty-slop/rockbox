/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The shelf: one album in front, its neighbours looking in from the sides. */
#include "pages.h"
#include "maker.h"
#include "play.h"
#include "shelf_layout.h"

enum { ID_FRONT = 1, ID_PREVIOUS, ID_NEXT, ID_GRID, ID_PLAY, ID_LETTERS };

/* Where the shelf stands is in 256ths of an album */
#define ALBUM            256
#define SIDE_PERCENT     84             /* a neighbour's size */
#define NEIGHBOUR_DIM    45
#define STEP_TICKS       (HZ / 5)
#define FLING_TICKS      (HZ * 2 / 3)
/* A flick runs as far as it would in this part of a second */
#define FLING_DIVISOR    4
/* Further than this away, the shelf jumps nearer first */
#define LONGEST_SLIDE    (3 * ALBUM)
#define LABEL_TICKS      (HZ * 3 / 4)

static struct ui_anim view;
static struct shelf_layout layout;      /* as last drawn */
static struct album front;              /* the texts' */
static int front_number = -1;
static bool front_plays;
static long label_until;                /* the large letter shows till then */

static enum { DRAG_NONE, DRAG_SHELF, DRAG_BAR } dragged;
static int drag_from;

static int neighbour_side(void)
{
    return layout.side * SIDE_PERCENT / 100;
}

/* From the front album's middle to the next one's */
static int album_distance(void)
{
    return layout.side / 2 + ui_metrics.gap + neighbour_side() / 2;
}

/* 1 or -1: the way the shelf moved last, where the next pictures are needed */
static int direction = 1;

static int clamp_view(int where)
{
    return ui_clamp(where, 0, (album_count() - 1) * ALBUM);
}

/* ---- moving ---- */

static void jump(int where)
{
    ui_anim_start(&view, where, where, 0, UI_EASE_OUT);
}

static void slide_to(int position, int ticks)
{
    int to = clamp_view(position * ALBUM), from = ui_anim_value(&view);

    from = ui_clamp(from, to - LONGEST_SLIDE, to + LONGEST_SLIDE);
    ui_anim_start(&view, from, to, ticks, UI_EASE_OUT);
    set_place(to / ALBUM);
}

static void show_label(void)
{
    label_until = *rb->current_tick + LABEL_TICKS;
}

static int key_step(int repeat)
{
    int fastest = MAX(album_count() / 60, 1);

    return MIN(repeat < 6 ? 1 : repeat < 16 ? 2 : repeat < 30 ? 4 :
                   repeat < 45 ? 10 : 25,
               fastest);
}

/* A fresh press goes on at the other end; a held key stops there */
static bool step(int towards, int repeat)
{
    int count = key_step(repeat), to = place() + towards * count;

    direction = towards;
    if (count > 1)
        show_label();
    if (repeat == 0 && !UI_TOUCH && to < 0)
        to = album_count() - 1;
    else if (repeat == 0 && !UI_TOUCH && to >= album_count())
        to = 0;
    slide_to(to, STEP_TICKS);
    return true;
}

static void fling(const struct ui_event *event)
{
    int velocity = ui_onward(event->velocity_x);
    int where = ui_anim_value(&view) -
                velocity / FLING_DIVISOR * ALBUM / album_distance();
    int position = (clamp_view(where) + ALBUM / 2) / ALBUM;

    direction = velocity > 0 ? -1 : 1;
    slide_to(position, FLING_TICKS);
}

/* ---- the pictures ---- */

static bool label_shows(void)
{
    return TIME_BEFORE(*rb->current_tick, label_until);
}

static void make_label(void)
{
    enum album_order order = order_now();

    picture_label_make(album_marks(order)[album_mark_at(order,
                                                        place())].label);
}

static void want_pictures(void)
{
    /* what is coming, before what goes */
    static const struct { int offset, side; } around[] = {
        { 0, LARGE_SIDE }, { 1, SMALL_SIDE }, { -1, SMALL_SIDE },
        { 1, LARGE_SIDE }, { 2, SMALL_SIDE }, { -2, SMALL_SIDE },
    };
    struct picture_wish wishes[ARRAYLEN(around)];
    int middle = (ui_anim_value(&view) + ALBUM / 2) / ALBUM, count = 0;
    /* the large letter needs the place of the last two */
    int used = ARRAYLEN(around) - (label_shows() ? 2 : 0);

    for (int i = 0; i < used; i++) {
        int position = middle + around[i].offset * direction;

        if (position >= 0 && position < album_count())
            wishes[count++] = (struct picture_wish){ number_at(position),
                                                     around[i].side };
    }
    pictures_want(wishes, count);
}

static bool is_moving(void)
{
    return dragged != DRAG_NONE || ui_anim_running(&view);
}

static void read_front(void)
{
    int number = number_at(place());
    bool is_new = number != front_number;

    if (is_new)
        album_read(number, &front);
    front_number = number;
    if (is_new || front_plays != is_playing(&front)) {
        front_plays = is_playing(&front);
        ui_redraw_rect(layout.texts);
    }
}

static void shelf_tick(void)
{
    static bool label_showed;

    maker_pause(is_moving());
    read_front();
    want_pictures();
    if (label_shows())
        make_label();
    if (pictures_load() || label_shows() != label_showed)
        ui_redraw_rect(layout.stage);
    label_showed = label_shows();
}

static void shelf_enter(void)
{
    pictures_arrange(2);
    jump(place() * ALBUM);
    dragged = DRAG_NONE;
    front_number = -1;
    label_until = *rb->current_tick;
    saved.opens_in_grid = false;
    shelf_tick();
}

/* ---- drawing the stage ---- */

static void draw_album(int position, int where)
{
    int away = position * ALBUM - where;
    int near = ALBUM - MIN(away < 0 ? -away : away, ALBUM);
    int side = neighbour_side() +
               (layout.side - neighbour_side()) * near / ALBUM;
    int first = ui_clamp(away, -ALBUM, ALBUM);
    int distance = (first * album_distance() +
                    (away - first) * (neighbour_side() + ui_metrics.gap)) /
                   ALBUM;
    int middle = rect_mid_x(layout.stage) + ui_onward(distance);
    struct rect r = { middle - side / 2, rect_mid_y(layout.stage) - side / 2,
                      side, side };
    int number = number_at(position);

    if (!ui_visible(r))
        return;
    struct picture_view picture = picture_of(number, side);
    draw_cover(r, picture.blocks, picture.side,
               NEIGHBOUR_DIM * (ALBUM - near) / ALBUM);
}

static void draw_label(void)
{
    struct rect r = rect_centered(layout.stage, SMALL_SIDE, SMALL_SIDE);
    struct picture_view picture = picture_of_label();

    if (!picture.blocks)
        return;
    ui_fill(rect_inset(r, -2, -2), ui_colors.background);
    draw_cover(r, picture.blocks, picture.side, 0);
}

static void draw_stage(void)
{
    int where = ui_anim_value(&view);
    int middle = (where + ALBUM / 2) / ALBUM;
    struct rect previous = ui_clip(layout.stage);

    for (int i = MAX(middle - 2, 0);
         ui_visible(layout.stage) && i <= MIN(middle + 2, album_count() - 1); i++)
        draw_album(i, where);
    if (TIME_BEFORE(ui_now(), label_until))
        draw_label();
    ui_clip_restore(previous);

    ui_target(rect_centered(layout.stage, layout.side, layout.side), ID_FRONT);
    if (UI_TOUCH) {
        int beside = (layout.stage.w - layout.side) / 2;
        struct rect sides = layout.stage;
        ui_target(rect_cut_left(&sides, beside), ID_PREVIOUS);
        ui_target(rect_cut_right(&sides, beside), ID_NEXT);
    }
}

/* ---- the rest ---- */

/* With a mark in front of it while it plays */
static void draw_title(struct rect r)
{
    int mark = front_plays ? ui_metrics.text : 0;
    const char *title = shown_title(front.title);
    int width = MIN(ui_text_width(title) + 2 + mark, r.w);

    r = rect_centered(r, width, r.h);
    ui_icon(rect_cut_left(&r, mark), front_plays ? UI_ICON_PLAY : UI_ICON_NONE,
            ui_colors.accent);
    ui_text(r, title, ui_colors.text, UI_LEFT);
}

static void draw_texts(void)
{
    struct rect r = layout.texts;
    char details[DETAILS_SIZE];

    draw_title(rect_cut_top(&r, ui_metrics.text));
    if (layout.lines < 2)
        return;
    ui_text(rect_cut_top(&r, ui_metrics.text),
            album_details(&front, details, sizeof(details)),
            ui_colors.text_dim, UI_CENTER);
}

static void draw_bar(void)
{
    int thickness = MIN(UI_SMALL ? 3 : 4, layout.bar.h);
    int last = MAX(album_count() - 1, 1);
    int grip = MAX(layout.bar.w / album_count(), UI_TOUCH ? 24 : 10);
    struct rect track = rect_centered(layout.bar, layout.bar.w, thickness);
    struct rect mark = track;

    grip = MIN(grip, layout.bar.w);
    rect_cut_left(&mark, (layout.bar.w - grip) *
                  MIN(ui_anim_value(&view) / 16, last * 16) / (last * 16));
    mark = rect_cut_left(&mark, grip);
    ui_fill_round(track, thickness / 2, ui_colors.outline);
    ui_fill_round(rect_inset(mark, 0, UI_TOUCH ? -2 : 0),
                  thickness / 2 + (UI_TOUCH ? 2 : 0), ui_colors.accent);
}

static void draw_buttons(struct rect r)
{
    ui_button(rect_column(r, 0, 3, ui_metrics.gap), ui_tr(COVERS_GRID),
              UI_SECONDARY, ID_GRID);
    ui_button(rect_column(r, 1, 3, ui_metrics.gap), ui_tr(COVERS_PLAY),
              UI_PRIMARY, ID_PLAY);
    ui_button(rect_column(r, 2, 3, ui_metrics.gap), "A-Z", UI_SECONDARY,
              ID_LETTERS);
}

static void lay_out(struct rect area)
{
    layout = shelf_lay_out(area, LARGE_SIDE, ui_metrics.text,
                           UI_TOUCH ? ui_metrics.target * 2 / 3
                                    : ui_metrics.gap * 2);
    layout.stage.x = 0;                 /* the neighbours go to the edges */
    layout.stage.w = LCD_WIDTH;
}

static void shelf_draw(void)
{
    struct rect area = ui_screen_area();

    if (UI_TOUCH)
        ui_header(&area, ui_tr(COVERS_NAME), true);
    else
        rect_cut_top(&area, ui_corner_rows() / 2);
    struct rect with_hint = area;
    ui_key_hint(&area, ui_tr(UI_OPEN), NULL);
    draw_up_down_hint(with_hint, ui_tr(UI_OPEN), "A-Z", ui_tr(COVERS_GRID));
    if (UI_TOUCH)
        draw_buttons(ui_cut_buttons(&area));

    lay_out(area);
    draw_stage();
    if (ui_visible(layout.texts))
        draw_texts();
    if (ui_visible(layout.bar))
        draw_bar();
    if (ui_anim_running(&view)) {
        ui_animate(layout.stage);
        ui_animate(layout.bar);
    }
}

/* ---- events ---- */

static bool activate(int target)
{
    switch (target) {
    case ID_PREVIOUS:
        return step(-1, 0);
    case ID_NEXT:
        return step(1, 0);
    case ID_GRID:
        switch_view();
        return true;
    case ID_PLAY:
        album_play(number_at(place()));
        return true;
    case ID_LETTERS:
        letters_open();
        return true;
    default:
        album_open(number_at(place()));
        return true;
    }
}

static void drag_bar(int x)
{
    int last = album_count() - 1;
    int along = ui_mirrored ? rect_right(layout.bar) - x : x - layout.bar.x;
    int position = along * last / MAX(layout.bar.w, 1);

    jump(clamp_view(position * ALBUM));
    set_place(ui_anim_value(&view) / ALBUM);
    show_label();
}

static bool is_on_bar(int x, int y)
{
    return rect_contains(rect_inset(layout.bar, -ui_metrics.margin, 0), x, y);
}

static bool finger_down(void)
{
    dragged = DRAG_NONE;
    drag_from = ui_anim_value(&view);
    if (ui_anim_running(&view))
        jump(drag_from);                /* a finger stops it */
    return false;
}

static bool drag(const struct ui_event *event)
{
    if (dragged == DRAG_NONE)
        dragged = is_on_bar(event->start_x, event->start_y) ? DRAG_BAR
                                                            : DRAG_SHELF;
    if (dragged == DRAG_BAR)
        drag_bar(event->x);
    else {
        jump(clamp_view(drag_from - ui_onward(event->x - event->start_x) *
                                    ALBUM / album_distance()));
        set_place((ui_anim_value(&view) + ALBUM / 2) / ALBUM);
    }
    ui_redraw_rect(layout.stage);
    ui_redraw_rect(layout.bar);
    return true;
}

static bool finger_up(const struct ui_event *event)
{
    if (dragged == DRAG_SHELF)
        fling(event);
    else if (dragged == DRAG_NONE)
        slide_to(place(), STEP_TICKS);
    dragged = DRAG_NONE;
    return true;
}

static bool shelf_event(const struct ui_event *event)
{
    if (event->type == ui_onward_key())
        return step(1, event->repeat);
    if (event->type == ui_backward_key())
        return step(-1, event->repeat);
    switch (event->type) {
    case UI_ACTIVATE:
        return activate(event->target);
    case UI_KEY_UP:
        if (event->repeat == 0)
            letters_open();
        return true;
    case UI_KEY_DOWN:
        if (event->repeat == 0)
            switch_view();
        return true;
    case UI_KEY_SELECT:
        return activate(ID_FRONT);
    case UI_TOUCH_DOWN:
        return finger_down();
    case UI_TOUCH_DRAG:
        return drag(event);
    case UI_TOUCH_UP:
        return finger_up(event);
    case UI_TOUCH_TAP:
        if (is_on_bar(event->x, event->y))
            drag_bar(event->x);
        return true;
    default:
        return menu_event(event);
    }
}

static bool shelf_owns_drag(int x, int y)
{
    return x >= UI_BACK_EDGE &&
           (rect_contains(layout.stage, x, y) || is_on_bar(x, y));
}

const struct ui_screen shelf_screen = {
    .name = "shelf", .enter = shelf_enter, .draw = shelf_draw,
    .event = shelf_event, .owns_drag = shelf_owns_drag, .tick = shelf_tick,
    .tick_hz = 25, .grid = true,
};
