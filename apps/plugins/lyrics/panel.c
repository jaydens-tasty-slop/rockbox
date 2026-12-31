/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "panel.h"
#include "view.h"

/* Cut the panel off the bottom; `*area` becomes the lyrics' */
static struct rect cut_panel(struct rect *area, int button_rows)
{
    int height = ui_metrics.text + 2 * ui_metrics.gap;

    if (UI_TOUCH)
        height += button_rows * (ui_metrics.button + ui_metrics.gap);
    return rect_cut_bottom(area, height);
}

struct rect panel_lyrics_area(int button_rows)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    ui_cut_key_hint(&area);
    cut_panel(&area, button_rows);
    return area;
}

struct rect panel_draw(int button_rows, const char *title, const char *text,
                       const char *select_hint, const char *right_hint)
{
    struct rect area = ui_screen_area(), panel;

    ui_header(&area, title, false);
    ui_key_hint(&area, select_hint, right_hint);
    panel = cut_panel(&area, button_rows);
    view_draw();
    rect_cut_top(&panel, ui_metrics.gap);
    struct rect row = rect_cut_top(&panel, ui_metrics.text);
#if !UI_TOUCH
    ui_icon(rect_cut_left(&row, row.h), UI_ICON_UP, ui_colors.accent);
    ui_icon(rect_cut_right(&row, row.h), UI_ICON_DOWN, ui_colors.accent);
#endif
    ui_text(row, text, ui_colors.text, UI_CENTER);
    rect_cut_top(&panel, ui_metrics.gap);
    return panel;
}
