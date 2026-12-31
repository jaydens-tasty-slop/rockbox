/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A meter with a needle. */
#include "meters.h"
#include "palette.h"
#include "plot.h"
#include "sine.h"
#include "samples.h"
#include "views.h"

#define SWEEP_DEGREES   48              /* to either side of upright */
#define RED_LEVEL       (-60)           /* the last 6 dB */
#define NEEDLE_WIDTH    UI_SUBPIXELS(UI_SMALL ? 2 : 3)

struct dial {
    int pivot_x, pivot_y;               /* 1/16 px */
    int radius;                         /* of the scale; pixels */
};

/* What is on the screen now */
static struct {
    int needle, peak;                   /* angles */
    char text[12];
} shown[CHANNELS];

static struct dial dial_in(struct rect area)
{
    int hub = UI_SMALL ? 4 : 10;
    int by_height = area.h - hub - ui_metrics.text - ui_metrics.gap * 2;
    /* the scale's ends are 0.74 of its radius from the middle, and there the
     * widest label is outside it */
    int by_width = (area.w / 2 - ui_text_width("-40")) * 100 / 74;
    int radius = MIN(by_height, by_width);

    return (struct dial){
        .pivot_x = UI_SUBPIXELS(rect_mid_x(area)),
        .pivot_y = UI_SUBPIXELS(rect_bottom(area) - hub -
                                (by_height - radius) / 2),
        .radius = radius,
    };
}

static int angle_of(int position)
{
    return DEGREES(SWEEP_DEGREES) * (2 * position - FULL_POSITION) /
           FULL_POSITION;
}

static int across(const struct dial *dial, int angle, int distance)
{
    return dial->pivot_x + sine(angle) * UI_SUBPIXELS(distance) / SINE_ONE;
}

static int down(const struct dial *dial, int angle, int distance)
{
    return dial->pivot_y - cosine(angle) * UI_SUBPIXELS(distance) / SINE_ONE;
}

/* A piece of the ray at an angle */
static void ray(const struct dial *dial, int angle, int from, int to,
                int thickness, ui_color color)
{
    ui_line_sub(across(dial, angle, from), down(dial, angle, from),
                across(dial, angle, to), down(dial, angle, to), thickness,
                color, 255);
}

static struct rect ray_bounds(const struct dial *dial, int angle, int from,
                              int to)
{
    int x0 = across(dial, angle, from) / 16, x1 = across(dial, angle, to) / 16;
    int y0 = down(dial, angle, from) / 16, y1 = down(dial, angle, to) / 16;
    struct rect ends = { MIN(x0, x1), MIN(y0, y1), abs(x1 - x0) + 1,
                         abs(y1 - y0) + 1 };

    return rect_inset(ends, -3, -3);
}

/* ---- drawing ---- */

static void draw_mark(const struct dial *dial, const struct scale_mark *mark)
{
    int angle = angle_of(mark->position);
    int outside = dial->radius + ui_metrics.text / 2 + (UI_SMALL ? 1 : 3);
    int width = ui_text_width(mark->label);
    struct rect label = { across(dial, angle, outside) / 16 - width / 2,
                          down(dial, angle, outside) / 16 -
                          ui_metrics.text / 2, width, ui_metrics.text };

    /* leaning out: room for the width of the text */
    label.x += sine(angle) * width / 3 / SINE_ONE;
    ray(dial, angle, dial->radius - (UI_SMALL ? 5 : 10), dial->radius,
        UI_SUBPIXELS(1), ui_colors.text_dim);
    ui_text(label, mark->label, ui_colors.text_dim, UI_CENTER);
}

/* Tenths of a decibel from mark to mark, so that the labels have room */
static int mark_spacing(const struct dial *dial)
{
    int arc = dial->radius * 2 * SWEEP_DEGREES * 71 / 4068;
    int labels = 0;
    struct scale_mark mark;

    while (scale_mark(labels, 120, &mark))
        labels++;
    return labels * ui_text_width("-48") > arc * 9 / 8 ? 240 : 120;
}

static void draw_scale(const struct dial *dial)
{
    int x = dial->pivot_x / 16, y = dial->pivot_y / 16;
    int thickness = UI_SMALL ? 2 : 3;
    int red = angle_of(level_position(RED_LEVEL)) * 360 / FULL_TURN;
    int spacing = mark_spacing(dial);
    struct scale_mark mark;

    ui_arc(x, y, dial->radius, thickness, -SWEEP_DEGREES, red,
           ui_colors.text_dim);
    ui_arc(x, y, dial->radius, thickness, red, SWEEP_DEGREES,
           ui_colors.negative);
    for (int i = 0; scale_mark(i, spacing, &mark); i++)
        draw_mark(dial, &mark);
}

static struct rect text_rect(struct rect area)
{
    struct rect line = rect_cut_bottom(&area, ui_metrics.text +
                                       ui_metrics.gap);

    line = rect_inset(line, ui_metrics.gap, 0);
    return rect_cut_right(&line, ui_text_width("-00.0 dB") + 1);
}

static int needle_reach(const struct dial *dial)
{
    return dial->radius - (UI_SMALL ? 3 : 6);
}

static void dial_draw(struct rect area, int channel, const struct meter *meter)
{
    struct dial dial = dial_in(area);
    struct rect name = rect_inset(area, ui_metrics.gap, 0);
    char peak[sizeof(shown[channel].text)];

    ui_card(area, 0);
    ui_text(rect_cut_bottom(&name, ui_metrics.text + ui_metrics.gap),
            meter_name(channel), ui_colors.text_dim, UI_LEFT);
    draw_scale(&dial);
    rb->strlcpy(peak, shown[channel].text, sizeof(peak));
    ui_number_signs(peak);
    ui_text(text_rect(area), peak, meter_peak_color(meter),
            UI_RIGHT);

    ray(&dial, shown[channel].peak, dial.radius - (UI_SMALL ? 5 : 9),
        dial.radius - 1, UI_SUBPIXELS(UI_SMALL ? 2 : 4), palette_first());
    ray(&dial, shown[channel].needle, 0, needle_reach(&dial), NEEDLE_WIDTH,
        ui_colors.text);
    ui_circle_sub(dial.pivot_x, dial.pivot_y, UI_SUBPIXELS(UI_SMALL ? 4 : 8),
                  palette_first(), 255);
}

/* ---- */

static void dial_enter(void)
{
    for (int i = 0; i < CHANNELS; i++) {
        shown[i].needle = shown[i].peak = angle_of(0);
        shown[i].text[0] = '\0';
    }
}

/* A ray moves: what it leaves and what it comes to */
static void move_ray(const struct dial *dial, int *angle, int new_angle,
                     int from, int to)
{
    if (*angle == new_angle)
        return;

    struct rect moved = ray_bounds(dial, *angle, from, to);
    plot_join(&moved, ray_bounds(dial, new_angle, from, to));
    *angle = new_angle;
    show_changed(moved);
}

static void dial_changed(struct rect area, int channel,
                         const struct meter *meter)
{
    struct dial dial = dial_in(area);
    char text[sizeof(shown[channel].text)];

    move_ray(&dial, &shown[channel].needle,
             angle_of(level_position(meter->level)), 0, needle_reach(&dial));
    move_ray(&dial, &shown[channel].peak,
             angle_of(level_position(meter->peak.peak)),
             dial.radius - (UI_SMALL ? 5 : 9), dial.radius);
    meter_peak_text(meter, text, sizeof(text));
    if (rb->strcmp(text, shown[channel].text)) {
        rb->strcpy(shown[channel].text, text);
        show_changed(text_rect(area));
    }
}

const struct meter_face dial_face = {
    .enter = dial_enter, .changed = dial_changed, .draw = dial_draw,
};
