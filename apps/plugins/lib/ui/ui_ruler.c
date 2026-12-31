/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A ruler moves under a pointer that stays in the middle. The value changes
 * at once; the ruler follows it, or the finger. */
#include "ui_internal.h"

#define ONE           16                /* of a value, for positions between */
#define MARKS_A_LABEL 10
#define SETTLE_TICKS  (HZ / 4)

/* ---- where it is ---- */

/* A value that was set without ui_ruler_move() is simply shown. A drag stops
 * within half a step of its value. */
static bool has_strayed(const struct ui_ruler *ruler)
{
    return abs(ruler->position.to - ruler->value * ONE) >
           ruler->step * ONE / 2;
}

static int position_now(const struct ui_ruler *ruler)
{
    return has_strayed(ruler) ? ruler->value * ONE
                              : ui_anim_value(&ruler->position);
}

/* ---- drawing ---- */

static void draw_label(struct rect r, const struct ui_ruler *ruler, int value,
                       int x)
{
    char text[12];

    if (ruler->label)
        ruler->label(text, sizeof(text), value);
    else
        rb->snprintf(text, sizeof(text), "%d", value);
    int width = ui_text_width(text) + 2;
    /* a part of a number would be another number */
    if (x - width / 2 < r.x || x - width / 2 + width > rect_right(r))
        return;
    ui_text((struct rect){ x - width / 2, r.y, width, r.h }, text,
            ui_colors.text_dim, UI_CENTER);
}

static void draw_mark(struct rect r, const struct ui_ruler *ruler, int value,
                      int x)
{
    bool labelled = value % (ruler->mark * MARKS_A_LABEL) == 0;
    bool halfway = value % (ruler->mark * MARKS_A_LABEL / 2) == 0;
    int height = labelled ? 7 : halfway ? 5 : 3;

    if (UI_SMALL)
        height = height * 2 / 3;
    ui_fill((struct rect){ x, r.y, 1, height },
            labelled ? ui_colors.text_dim : ui_colors.outline);
    rect_cut_top(&r, height);
    if (labelled && r.h >= ui_metrics.text && !ui_is_read())
        draw_label(r, ruler, value, x);
}

static void draw_pointer(struct rect r)
{
    int width = UI_SMALL ? 1 : 2;

    ui_fill((struct rect){ rect_mid_x(r) - width / 2, r.y, width,
                           UI_SMALL ? 6 : 8 }, ui_colors.accent);
}

void ui_ruler(struct rect r, struct rect grip, struct ui_ruler *ruler)
{
    int position = position_now(ruler);
    int middle = (position / ONE - ruler->min) / ruler->mark;
    int reach = r.w / 2 / ruler->pixels + MARKS_A_LABEL / 2;
    int last = MIN(middle + reach, (ruler->max - ruler->min) / ruler->mark);
    struct rect previous = ui_clip(r);

    ruler->grip = grip;
    for (int i = MAX(middle - reach, 0); i <= last; i++) {
        int value = ruler->min + i * ruler->mark;
        draw_mark(r, ruler, value, rect_mid_x(r) + (value * ONE - position) *
                                   ruler->pixels / (ruler->mark * ONE));
    }
    ui_clip_restore(previous);
    draw_pointer(r);
    if (!has_strayed(ruler) && ui_anim_running(&ruler->position))
        ui_animate(r);
}

/* ---- moving it ---- */

void ui_ruler_move(struct ui_ruler *ruler, int value)
{
    int from = position_now(ruler);

    ruler->value = ui_clamp(value, ruler->min, ruler->max);
    ui_anim_start(&ruler->position, from, ruler->value * ONE, SETTLE_TICKS,
                  UI_EASE_OUT);
    ui_redraw();
}

static void drag(struct ui_ruler *ruler, int distance)
{
    int step = ruler->step * ONE;
    int position = ruler->drag_from -
                   distance * ruler->mark * ONE / ruler->pixels;

    position = ui_clamp(position, ruler->min * ONE, ruler->max * ONE);
    int steps = (position - ruler->min * ONE + step / 2) / step;
    ruler->value = MIN(ruler->min + steps * ruler->step, ruler->max);
    ui_anim_start(&ruler->position, position, position, 0, UI_EASE_LINEAR);
    ui_redraw();
}

/* A flick goes on for a quarter of a second */
static void let_go(struct ui_ruler *ruler, int velocity)
{
    int flown = velocity / 4 * ruler->mark / ruler->pixels;

    ui_ruler_move(ruler, ruler->value - flown / ruler->step * ruler->step);
}

bool ui_ruler_event(struct ui_ruler *ruler, const struct ui_event *event)
{
    if ((event->type != UI_TOUCH_DOWN && event->type != UI_TOUCH_DRAG &&
         event->type != UI_TOUCH_UP) ||
        !rect_contains(ruler->grip, event->start_x, event->start_y))
        return false;
    if (event->type == UI_TOUCH_DOWN) {
        ruler->drag_from = position_now(ruler);
        return false;                   /* it may be a tap on something */
    }
    if (event->type == UI_TOUCH_DRAG)
        drag(ruler, event->x - event->start_x);
    else
        let_go(ruler, event->velocity_x);
    return true;
}
