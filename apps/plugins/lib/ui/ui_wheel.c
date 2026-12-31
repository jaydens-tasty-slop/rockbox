/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A wheel is at rest on its value. When the value changes the wheel is
 * drawn away from it by `offset`, which then runs to nothing. */
#include "ui_internal.h"

#define ONE_STEP     256                /* of the offset */
#define STEP_TICKS   (HZ / 7)
#define FLING_TICKS  (HZ * 4 / 5)
#define FLING_MIN    150                /* px a second */

/* The value in the middle is large and the ones around it small */
static int large_height(const struct ui_wheel *wheel)
{
    char widest[12];

    rb->snprintf(widest, sizeof(widest), "%0*d", wheel->digits, wheel->max);
    return ui_digits_fit(wheel->area.w - 2 * ui_metrics.gap,
                         wheel->area.h * 42 / 100, widest);
}

static int spacing(const struct ui_wheel *wheel)
{
    int part = wheel->area.h * 37 / 100;

    /* names are as large as the one in the middle */
    return wheel->names && ui_has_large_font() ? MAX(part, ui_metrics.text)
                                               : part;
}

static int step_count(const struct ui_wheel *wheel)
{
    return (wheel->max - wheel->min) / wheel->step + 1;
}

static int step_index(const struct ui_wheel *wheel)
{
    return (wheel->value - wheel->min) / wheel->step;
}

/* An index beyond the ends comes round again, or is -1 where the wheel has
 * ends */
static int resolve_index(const struct ui_wheel *wheel, int index)
{
    int count = step_count(wheel);

    if (index >= 0 && index < count)
        return index;
    return wheel->wraps ? ((index % count) + count) % count : -1;
}

/* ---- drawing ---- */

/* `large`: large_height() */
static void draw_value(const struct ui_wheel *wheel, int index, int away,
                       int large)
{
    int small = MAX(large * 2 / 5, 9);
    int height = large + (small - large) * MIN(abs(away), ONE_STEP) / ONE_STEP;
    struct rect r = wheel->area;

    r.y += (r.h - height) / 2 + away * spacing(wheel) / ONE_STEP;
    r.h = height;
    if (!ui_visible(rect_inset(r, 0, -ui_metrics.text)))
        return;

    ui_color near_color = ui_is_focused(wheel->id) ? ui_colors.accent
                                                   : ui_colors.text;
    ui_color color = ui_mix(near_color, ui_colors.background,
                            abs(away) * 60 / ONE_STEP);

    index = resolve_index(wheel, index);
    if (index < 0)
        return;
    if (wheel->names)
        ui_text(r, wheel->names[index], color, UI_CENTER);
    else {
        char digits[12];
        rb->snprintf(digits, sizeof(digits), "%0*d", wheel->digits,
                     wheel->min + index * wheel->step);
        ui_digits(r, digits, color, UI_CENTER);
    }
}

static void say_value(const struct ui_wheel *wheel)
{
    char number[12];

    rb->snprintf(number, sizeof(number), "%d", wheel->value);
    ui_speech_value(wheel->area, wheel->names
                                 ? wheel->names[step_index(wheel)] : number);
}

void ui_wheel(struct rect r, struct ui_wheel *wheel)
{
    wheel->area = r;
    ui_target(r, wheel->id);
    if (ui_not_needed_in_strip(r))
        return;

    int large = large_height(wheel);
    struct rect well = rect_centered(r, r.w, large + ui_metrics.gap * 2);
    struct rect previous = ui_clip(r);
    ui_fill_round(well, ui_metrics.radius,
                  ui_is_pressed(wheel->id) ? ui_colors.surface_high
                                           : ui_colors.surface);

    if (UI_SPEECH && ui_speech_reads()) {
        say_value(wheel);
        ui_clip_restore(previous);
        return;
    }
    int offset = ui_anim_value(&wheel->offset);
    int middle = step_index(wheel) -
                 (offset + (offset < 0 ? -ONE_STEP / 2 : ONE_STEP / 2)) /
                 ONE_STEP;
    for (int index = middle - 2; index <= middle + 2; index++)
        draw_value(wheel, index,
                   (index - step_index(wheel)) * ONE_STEP + offset, large);
    if (ui_is_focused(wheel->id))
        ui_outline_round(well, ui_metrics.radius, 2, ui_colors.accent);
    ui_clip_restore(previous);

    if (ui_anim_running(&wheel->offset))
        ui_animate(r);
}

/* ---- events ---- */

/* Change the value by some steps; returns how many it could */
static int turn(struct ui_wheel *wheel, int steps)
{
    int index = step_index(wheel) + steps;
    int limited = ui_clamp(index, 0, step_count(wheel) - 1);

    if (wheel->wraps)
        limited = resolve_index(wheel, index);
    else
        steps = limited - step_index(wheel);
    wheel->value = wheel->min + limited * wheel->step;
    return steps;
}

/* Turn it, and let what is drawn catch up from `offset` */
static void turn_smoothly(struct ui_wheel *wheel, int steps, int offset,
                          int ticks)
{
    steps = turn(wheel, steps);
    ui_anim_start(&wheel->offset, offset + steps * ONE_STEP, 0, ticks,
                  UI_EASE_OUT);
    ui_redraw();                        /* what follows from the value too */
}

static void drag(struct ui_wheel *wheel, int distance)
{
    int moved = distance * ONE_STEP / spacing(wheel);
    int steps = -(moved + (moved < 0 ? -ONE_STEP / 2 : ONE_STEP / 2)) /
                ONE_STEP;

    wheel->value = wheel->drag_value;
    int turned = turn(wheel, steps);
    int offset = turned == steps ? moved + steps * ONE_STEP : 0;
    ui_anim_start(&wheel->offset, offset, offset, 0, UI_EASE_LINEAR);
    ui_redraw();
}

static void let_go(struct ui_wheel *wheel, int velocity)
{
    int offset = ui_anim_value(&wheel->offset);
    int steps = abs(velocity) < FLING_MIN ? 0
              : -velocity / 4 / spacing(wheel);

    turn_smoothly(wheel, steps, offset, steps ? FLING_TICKS : STEP_TICKS);
}

/* A tap above or below the middle turns it that way */
static bool tap(struct ui_wheel *wheel, int y)
{
    int from_middle = y - rect_mid_y(wheel->area);

    if (abs(from_middle) <= large_height(wheel) / 2)
        return false;
    turn_smoothly(wheel, from_middle < 0 ? -1 : 1,
                  ui_anim_value(&wheel->offset), STEP_TICKS);
    return true;
}

bool ui_wheel_event(struct ui_wheel *wheel, const struct ui_event *event)
{
    int faster = event->repeat > 12 ? 5 : 1;

    /* Down turns the wheel, so Right leads on to what is below */
    if (event->type == ui_onward_key())
        return ui_is_focused(wheel->id) && event->repeat == 0 &&
               !ui_focus_can_move(event->type) &&
               ui_move_focus(UI_KEY_DOWN, false);
    switch (event->type) {
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        if (!ui_is_focused(wheel->id))
            return false;
        turn_smoothly(wheel, event->type == UI_KEY_UP ? faster : -faster,
                      ui_anim_value(&wheel->offset), STEP_TICKS);
        return true;
    case UI_TOUCH_DOWN:
        if (event->target == wheel->id)
            wheel->drag_value = wheel->value;
        return false;
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
        if (!rect_contains(wheel->area, event->start_x, event->start_y))
            return false;
        if (event->type == UI_TOUCH_DRAG)
            drag(wheel, event->y - event->start_y);
        else
            let_go(wheel, event->velocity_y);
        return true;
    case UI_ACTIVATE:
        return event->target == wheel->id && event->y > 0 &&
               tap(wheel, event->y);
    default:
        return false;
    }
}
