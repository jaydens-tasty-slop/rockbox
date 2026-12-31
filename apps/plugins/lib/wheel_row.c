/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "wheel_row.h"
#include "plugintexts/ui.h"

struct ui_wheel wheels[MOST_WHEELS];

void wheel_set_up(int index, int id, int min, int max)
{
    wheels[index] = (struct ui_wheel){
        .min = min, .max = max, .step = 1, .id = id,
    };
}

void wheel_set_up_digits(int index, int id, int max)
{
    wheel_set_up(index, id, 0, max);
    wheels[index].wraps = true;
    wheels[index].digits = 2;
}

/* The characters a wheel's values take; names are in the smaller UI font */
static int value_length(const struct ui_wheel *wheel)
{
    int length = 1;

    if (wheel->names)
        return 2;
    for (int most = wheel->max; most >= 10; most /= 10)
        length++;
    return MAX(length, wheel->digits);
}

static int total_length(const struct ui_wheel *wheels, int count)
{
    int total = 0;

    for (int i = 0; i < count; i++)
        total += value_length(&wheels[i]);
    return total;
}

/* From the left in every language, as times are */
static void draw_wheels(struct rect r, struct ui_wheel *wheels, int count,
                        const char *separator)
{
    int gap = separator ? ui_metrics.gap * 2 : ui_metrics.gap;
    int padding = 2 * ui_metrics.gap;       /* of the wheels themselves */
    int room = r.w - (count - 1) * gap - count * padding;
    int total = total_length(wheels, count);

    for (int i = 0; i < count; i++) {
        int width = padding + room * value_length(&wheels[i]) / total;

        if (i > 0) {
            struct rect between = rect_cut_left(&r, gap);
            if (separator && !wheels[i].names)
                ui_digits(rect_centered(between, gap, r.h / 4), separator,
                          ui_colors.text_dim, UI_CENTER);
        }
        ui_wheel(rect_cut_left(&r, width), &wheels[i]);
    }
}

void wheel_row_draw(struct rect r, struct ui_wheel *wheels, int count,
                    const char *separator)
{
    bool mirrored = ui_mirror_pause();

    draw_wheels(r, wheels, count, separator);
    ui_mirror_resume(mirrored);
}

bool wheel_row_event(struct ui_wheel *wheels, int count,
                     const struct ui_event *event)
{
    for (int i = 0; i < count; i++)
        if (ui_wheel_event(&wheels[i], event))
            return true;
    return false;
}

bool step_through_fields(const struct ui_event *event, int first_id,
                         int last_id)
{
    int focus = ui_focus();

    if (!ui_is_focused(focus))
        return false;
    if (event->type == ui_onward_key())
        focus = focus < last_id ? focus + 1 : first_id;
    else if (event->type == ui_backward_key() && focus > first_id)
        focus--;
    else
        return false;
    ui_set_focus_only(focus);
    return true;
}

bool is_select_on_wheel(const struct ui_event *event, int last_wheel_id)
{
    int focus = ui_focus();

    return event->type == UI_KEY_SELECT &&
           (!ui_is_focused(focus) || (focus > 0 && focus <= last_wheel_id));
}

void wheels_done_draw(struct rect *area, const char *label,
                      enum ui_button_style style)
{
    ui_key_hint(area, label, ui_tr(UI_NEXT));
    if (UI_TOUCH) {
        ui_button(ui_cut_buttons(area), label, style,
                  ID_WHEELS_DONE);
        rect_cut_bottom(area, ui_metrics.gap);
    }
}

bool wheels_done_event(const struct ui_event *event, int last_wheel_id)
{
    return is_select_on_wheel(event, last_wheel_id) ||
           (event->type == UI_ACTIVATE && event->target == ID_WHEELS_DONE);
}
