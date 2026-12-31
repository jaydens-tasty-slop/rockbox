/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "controls.h"
#include "options.h"
#include "source.h"
#include "views.h"

#define DOTS_HEIGHT     (UI_SMALL ? 8 : 14)

/* The first time, how to change the view is said in place of the artist */
static bool hint_given;
static bool hint_shown;

static int top_height(void)
{
    /* with keys the dots are under the name, with touch among the buttons */
    return ui_metrics.header + (UI_TOUCH ? ui_metrics.gap : DOTS_HEIGHT);
}

static int bottom_height(void)
{
    int lines = 2 * ui_metrics.text + 2 * ui_metrics.gap;

    if (UI_TOUCH)
        return lines + ui_metrics.button + 2 * ui_metrics.gap +
               ui_metrics.margin;
    return lines + ui_metrics.gap + ui_metrics.hint;
}

struct ui_overlay controls = {
    .top_height = top_height, .bottom_height = bottom_height,
};

void controls_show(void)
{
    if (!ui_overlay_is_shown(&controls)) {
        hint_shown = !hint_given;
        hint_given = true;
    }
    ui_overlay_show(&controls);
}

/* ---- */

static const char *second_line(void)
{
    if (hint_shown)
        return ui_tr(ui_has_few_lines() ? VISUALIZER_HINT_VIEWS_SHORT
                                        : VISUALIZER_HINT_VIEWS);
    return source_detail();
}

static void draw_text_lines(struct rect strip)
{
    ui_text(rect_cut_top(&strip, ui_metrics.text), source_title(),
            ui_colors.text, UI_CENTER);
    ui_text(rect_cut_top(&strip, ui_metrics.text), second_line(),
            ui_colors.text_dim, UI_CENTER);
}

static const char *style_name(void)
{
    const struct view *view = views[options.view];

    return view->style_count > 1
           ? ui_tr(view->styles[view_style(options.view)]) : NULL;
}

/* The style's button, the dots and the freeze button; with keys, what they
 * do */
static void draw_actions(struct rect strip, bool frozen)
{
#if UI_TOUCH
    struct rect row = rect_cut_top(&strip, ui_metrics.button);
    struct rect left = rect_cut_left(&row, row.w / 3);
    struct rect right = rect_cut_right(&row, ui_metrics.button);

    if (style_name())
        ui_button(left, style_name(), UI_SECONDARY, ID_STYLE);
    ui_page_dots(row, options.view, VIEW_COUNT);
    ui_icon_button(right, frozen ? UI_ICON_PLAY : UI_ICON_PAUSE,
                   frozen ? UI_PRIMARY : UI_SECONDARY, ID_FREEZE);
#else
    ui_key_hint(&strip, ui_tr(frozen ? VISUALIZER_GO_ON : VISUALIZER_FREEZE),
                style_name() ? ui_tr(VISUALIZER_STYLE) : NULL);
#endif
}

void controls_draw(bool frozen)
{
    struct rect top, bottom;

    if (!ui_overlay_draw(&controls, &top, &bottom))
        return;
    ui_header(&top, ui_tr(views[options.view]->title), true);
#if !UI_TOUCH
    ui_page_dots(top, options.view, VIEW_COUNT);
#endif
    draw_text_lines(bottom);
    rect_cut_top(&bottom, 2 * ui_metrics.text + ui_metrics.gap);
    draw_actions(bottom, frozen);
}
