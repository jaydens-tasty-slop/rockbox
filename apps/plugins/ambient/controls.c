/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "controls.h"
#include "sleep_timer.h"
#include "view.h"

#define BAR_HEIGHT      (UI_TOUCH ? 28 : 6)

static struct ui_slider brightness_bar = {
    .min = 0, .max = 100, .step = 1, .id = ID_BRIGHTNESS,
};
static struct rect color_bar;           /* where it was drawn; w 0: isn't */

static int top_height(void)
{
    return ui_metrics.header + (UI_TOUCH ? ui_metrics.gap : 0);
}

static int bottom_height(void)
{
    int bars = UI_TOUCH && view_light() ? 2 : 1;
    int height = 2 * ui_metrics.text + bars * BAR_HEIGHT +
                 3 * ui_metrics.gap;

    if (UI_TOUCH)
        return height + ui_metrics.button + ui_metrics.margin;
    return height + ui_metrics.hint;
}

struct ui_overlay controls = {
    .top_height = top_height, .bottom_height = bottom_height,
};

/* ---- drawing ---- */

static void draw_text_lines(struct rect *area)
{
    struct rect first = rect_cut_top(area, ui_metrics.text);
    char text[64];

    rb->snprintf(text, sizeof(text), "%d%%", view_brightness());
    ui_text_pair(first, view_detail(), ui_colors.text, text, ui_colors.text);

    if (sleep_timer_is_on())
        rb->snprintf(text, sizeof(text), ui_tr(AMBIENT_OFF_IN),
                     sleep_timer_minutes_left());
    else if (UI_TOUCH)
        rb->strlcpy(text, view_light() ? ui_line_that_fits(area->w,
                                             ui_tr(AMBIENT_DRAG_HINT),
                                             ui_tr(AMBIENT_DRAG_HINT_SHORT))
                                       : ui_tr(AMBIENT_TOUCH_HINT),
                    sizeof(text));
    else
        rb->strlcpy(text, ui_tr(view_light() ? AMBIENT_LEAVE_HINT
                                             : AMBIENT_LOOK_HINT),
                    sizeof(text));
    ui_text(rect_cut_top(area, ui_metrics.text), text, ui_colors.text_dim,
            UI_LEFT);
}

static void draw_color_bar(struct rect r)
{
    struct rect bar = rect_centered(r, r.w, UI_TOUCH ? 10 : r.h);
    int knob = bar.x + view_place() * (bar.w - 1) / STRIP_LENGTH;

    color_bar = r;
    for (int x = 0; x < bar.w; x++)
        ui_fill((struct rect){ bar.x + x, bar.y, 1, bar.h },
                light_color(view_light(), x * STRIP_LENGTH / bar.w));
    if (UI_TOUCH) {
        ui_circle(knob, rect_mid_y(r), 10, ui_colors.text);
        ui_circle(knob, rect_mid_y(r), 7, view_color());
    } else {
        ui_fill((struct rect){ knob - 2, r.y, 5, r.h }, ui_colors.background);
        ui_fill((struct rect){ knob - 1, r.y, 3, r.h }, ui_colors.text);
    }
}

#if UI_TOUCH
static void draw_bars(struct rect *area)
{
    struct rect row = rect_cut_top(area, BAR_HEIGHT);

    ui_icon(rect_cut_left(&row, ui_metrics.icon), UI_ICON_LIGHT,
            ui_colors.text_dim);
    rect_cut_left(&row, ui_metrics.gap);
    brightness_bar.value = view_brightness();
    ui_slider(row, &brightness_bar);
    if (!view_light())
        return;
    row = rect_cut_top(area, BAR_HEIGHT);
    struct rect swatch = rect_cut_left(&row, ui_metrics.icon);
    ui_circle(rect_mid_x(swatch), rect_mid_y(swatch), swatch.w / 2 - 1,
              view_color());
    rect_cut_left(&row, ui_metrics.gap);
    /* as long as the slider above, whose knob needs room at the ends */
    draw_color_bar(rect_inset(row, 8, 0));
}

static void draw_actions(struct rect *area)
{
    struct rect row = rect_cut_top(area, ui_metrics.button);

    if (view_style() && !ui_has_large_font()) {
        ui_button(rect_cut_left(&row, row.w * 36 / 100), view_style(),
                  UI_SECONDARY, ID_STYLE);
        rect_cut_left(&row, ui_metrics.gap);
    }
    ui_icon_button(rect_cut_right(&row, ui_metrics.button), UI_ICON_CLOCK,
                   sleep_timer_is_on() ? UI_POSITIVE : UI_SECONDARY,
                   ID_SLEEP);
    rect_cut_right(&row, ui_metrics.gap);
    if (view_style() && ui_has_large_font())
        ui_buttons_in(row, (struct ui_choice){ view_style(), UI_SECONDARY,
                                               ID_STYLE },
                      (struct ui_choice){ ui_tr(AMBIENT_SCENES), UI_PRIMARY,
                                          ID_SCENES });
    else
        ui_button(row, ui_tr(AMBIENT_SCENES), UI_PRIMARY, ID_SCENES);
}
#else
static void draw_bars(struct rect *area)
{
    struct rect row = rect_cut_top(area, BAR_HEIGHT);

    if (view_light())
        draw_color_bar(row);
    else
        ui_progress(row, view_brightness() * 10, ui_colors.accent);
}

static void draw_actions(struct rect *area)
{
    ui_key_hint(area, ui_tr(AMBIENT_SCENES),
                ui_tr(view_light() ? AMBIENT_COLOUR : view_scene()->action));
}
#endif

void controls_draw(void)
{
    struct rect top, bottom;

    color_bar.w = brightness_bar.area.w = 0;
    if (!ui_overlay_draw(&controls, &top, &bottom))
        return;
    ui_header(&top, view_name(state.view), true);
    draw_text_lines(&bottom);
    rect_cut_top(&bottom, ui_metrics.gap);
    draw_bars(&bottom);
    rect_cut_top(&bottom, ui_metrics.gap);
    draw_actions(&bottom);
}

/* ---- the bars ---- */

bool controls_drag(const struct ui_event *event)
{
    if (event->type != UI_TOUCH_DOWN && event->type != UI_TOUCH_DRAG)
        return false;
    if (rect_contains(color_bar, event->start_x, event->start_y))
        view_set_place((event->x - color_bar.x) * STRIP_LENGTH / color_bar.w);
    else if (ui_slider_event(&brightness_bar, event))
        view_set_brightness(brightness_bar.value);
    else
        return false;
    ui_overlay_keep(&controls);
    return true;
}
