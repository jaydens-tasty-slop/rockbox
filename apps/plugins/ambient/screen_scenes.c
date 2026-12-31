/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The list of lights and scenes. */
#include "lamp.h"
#include "view.h"

enum { ID_ROWS = 1 };

/* A light's own colour, or two of a scene's, the second in front */
static void draw_swatch(struct rect r, int view)
{
    int radius = MIN(r.w, r.h) / 2, x = r.x + radius, y = rect_mid_y(r);

    if (view < VIEW_SCENES) {
        ui_circle(x, y, radius, light_color(&lights[view],
                                            state.light[view].place));
        return;
    }
    const ui_color *swatch = scenes[view - VIEW_SCENES]->swatch;
    ui_circle(x, y, radius, swatch[0]);
    ui_circle(x + radius / 4, y + radius / 4, radius / 2, swatch[1]);
}

static void draw_row(struct rect r, int view, bool focused)
{
    int size = MIN(r.h - 4, ui_metrics.icon * 5 / 4);
    struct rect left = rect_cut_left(&r, size);

    (void)focused;
    draw_swatch(rect_centered(left, size, size), view);
    rect_cut_left(&r, ui_metrics.gap + 2);
    if (view == state.view)
        ui_spoken_state(r, true);
    if (view == state.view)
        ui_icon(rect_cut_right(&r, ui_metrics.icon), UI_ICON_CHECK,
                ui_colors.accent);
    ui_text(r, view_name(view), ui_colors.text, UI_LEFT);
}

static struct ui_list list = {
    .count = VIEW_COUNT, .first_id = ID_ROWS, .draw_row = draw_row,
};

static bool is_shown_first;

static void enter(void)
{
    is_shown_first = true;
    ui_set_focus(ID_ROWS + state.view);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(AMBIENT_LIGHTS_AND_SCENES), false);
    ui_key_hint_if_room(&area, ui_tr(AMBIENT_SHOW));
    ui_list(area, &list);
}

/* The list knows its size only once it has been drawn */
static void tick(void)
{
    if (is_shown_first)
        ui_list_show(&list, state.view);
    is_shown_first = false;
    ui_set_tick_rate(0);
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    state.view = event->target - ID_ROWS;
    ui_pop();
    return true;
}

void scenes_open(void)
{
    static const struct ui_screen scenes_screen = {
        .name = "scenes", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = 10,
    };

    ui_push(&scenes_screen);
}
