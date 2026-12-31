/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui.h"

#define SHOWN_FOR   (4 * HZ)
#define SLIDE_TIME  (HZ / 5)
#define ALL         256                 /* the slide: this much is in view */

static struct rect strip(int y, int height)
{
    return (struct rect){ 0, y, LCD_WIDTH, height };
}

bool ui_overlay_is_shown(const struct ui_overlay *overlay)
{
    return overlay->slide.to == ALL;
}

bool ui_overlay_is_sliding(const struct ui_overlay *overlay)
{
    return ui_anim_running(&overlay->slide);
}

void ui_overlay_keep(struct ui_overlay *overlay)
{
    overlay->used_at = *rb->current_tick;
}

void ui_overlay_show(struct ui_overlay *overlay)
{
    ui_overlay_keep(overlay);
    if (!ui_overlay_is_shown(overlay))
        ui_anim_retarget(&overlay->slide, ALL, SLIDE_TIME);
}

void ui_overlay_hide(struct ui_overlay *overlay)
{
    if (ui_overlay_is_shown(overlay))
        ui_anim_retarget(&overlay->slide, 0, SLIDE_TIME);
}

void ui_overlay_redraw(const struct ui_overlay *overlay)
{
    int bottom = overlay->bottom_height();

    ui_redraw_rect(strip(0, overlay->top_height()));
    ui_redraw_rect(strip(LCD_HEIGHT - bottom, bottom));
}

void ui_overlay_tick(struct ui_overlay *overlay)
{
    bool slides = ui_overlay_is_sliding(overlay);

    if (slides || overlay->was_sliding) /* and once more at its end */
        ui_overlay_redraw(overlay);
    overlay->was_sliding = slides;
    if (TIME_AFTER(*rb->current_tick, overlay->used_at + SHOWN_FOR))
        ui_overlay_hide(overlay);
}

static struct rect draw_strip(int y, int height)
{
    struct rect r = strip(y, height);

    ui_fill(r, ui_colors.background);
    return rect_inset(r, ui_metrics.margin, 0);
}

bool ui_overlay_draw(const struct ui_overlay *overlay, struct rect *top,
                     struct rect *bottom)
{
    int in_view = ui_anim_value(&overlay->slide);
    int top_height = overlay->top_height();
    int bottom_height = overlay->bottom_height();

    if (!ui_overlay_is_shown(overlay) && !ui_overlay_is_sliding(overlay))
        return false;
    *top = draw_strip(-(top_height * (ALL - in_view) / ALL), top_height);
    *bottom = draw_strip(LCD_HEIGHT - bottom_height +
                         bottom_height * (ALL - in_view) / ALL,
                         bottom_height);
    rect_cut_top(bottom, ui_metrics.gap);
    return true;
}

struct rect ui_overlay_free_part(const struct ui_overlay *overlay)
{
    int top = 0, bottom = 0;

    if (ui_overlay_is_shown(overlay) && !ui_overlay_is_sliding(overlay)) {
        top = overlay->top_height();
        bottom = overlay->bottom_height();
    }
    return strip(top, LCD_HEIGHT - top - bottom);
}
