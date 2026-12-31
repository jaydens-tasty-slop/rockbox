/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A meter with an upright bar: solid up to the average, paler up to the peak
 * of this moment, and a mark at the highest peak. */
#include "meters.h"
#include "palette.h"
#include "plot.h"
#include "samples.h"
#include "views.h"

#define SEGMENT     (UI_SMALL ? 3 : 6)  /* a segment's height with its gap */
#define RED_LEVEL   (-60)               /* the last 6 dB */

/* The parts of a meter's area */
struct layout { struct rect gutter, bar, text; };

/* What is on the screen now; heights in 1/16 px */
static struct {
    int average, peak, highest;
    char text[12];
} shown[CHANNELS];

static struct layout layout_in(struct rect area)
{
    struct layout layout;

    layout.text = rect_cut_bottom(&area, ui_metrics.text + ui_metrics.gap);
    rect_cut_top(&area, ui_metrics.text / 2);
    layout.gutter = rect_cut_left(&area, plot_gutter());
    area.h -= area.h % SEGMENT;
    layout.bar = area;
    return layout;
}

static ui_color segment_color(struct rect bar, int y)
{
    int position = (rect_bottom(bar) - y) * FULL_POSITION / bar.h;

    if (position > level_position(RED_LEVEL))
        return ui_colors.negative;
    return palette_bar(position);
}

static void draw_segment(struct rect bar, int y, int channel)
{
    struct rect segment = { bar.x, y, bar.w, SEGMENT - 1 };
    ui_color color = segment_color(bar, y);
    int top = UI_SUBPIXELS(segment.y);
    int bottom = UI_SUBPIXELS(rect_bottom(segment));

    if (!ui_visible(segment))
        return;
    ui_fill(segment, ui_colors.surface);
    plot_bar(bar.x, bar.w, MAX(top, shown[channel].peak),
             MIN(bottom, shown[channel].average),
             ui_mix(ui_colors.surface, color, 45));
    plot_bar(bar.x, bar.w, MAX(top, shown[channel].average), bottom, color);
}

static void bar_draw(struct rect area, int channel, const struct meter *meter)
{
    struct layout layout = layout_in(area);
    struct rect bar = layout.bar;
    char text[16];

    plot_scale(bar, layout.gutter);
    for (int y = bar.y; y < rect_bottom(bar); y += SEGMENT)
        draw_segment(bar, y, channel);
    if (shown[channel].highest < UI_SUBPIXELS(rect_bottom(bar)))
        plot_bar(bar.x, bar.w, shown[channel].highest,
                 shown[channel].highest + UI_SUBPIXELS(2), ui_colors.text);

    rb->snprintf(text, sizeof(text), "%s %s", meter_name(channel),
                 shown[channel].text);
    ui_number_signs(text);
    ui_text(layout.text, text, meter_peak_color(meter), UI_CENTER);
}

static void bar_enter(void)
{
    for (int i = 0; i < CHANNELS; i++) {
        /* the bottom, wherever that is */
        shown[i].average = shown[i].peak = shown[i].highest =
            UI_SUBPIXELS(LCD_HEIGHT);
        shown[i].text[0] = '\0';
    }
}

/* An end of the bar moves */
static void move_end(struct rect bar, int *end, int new_end, int thickness)
{
    if (*end == new_end)
        return;
    show_changed(plot_rows(bar, MIN(*end, new_end),
                           MAX(*end, new_end) + thickness));
    *end = new_end;
}

static void bar_changed(struct rect area, int channel,
                        const struct meter *meter)
{
    struct layout layout = layout_in(area);
    struct rect bar = layout.bar;
    char text[sizeof(shown[channel].text)];

    move_end(bar, &shown[channel].average,
             plot_height(bar, level_position(meter->level)), 0);
    move_end(bar, &shown[channel].peak,
             plot_height(bar, level_position(meter->peak.level)), 0);
    move_end(bar, &shown[channel].highest,
             plot_height(bar, level_position(meter->peak.peak)),
             UI_SUBPIXELS(2));
    meter_peak_text(meter, text, sizeof(text));
    if (rb->strcmp(text, shown[channel].text)) {
        rb->strcpy(shown[channel].text, text);
        show_changed(layout.text);
    }
}

const struct meter_face bar_face = {
    .enter = bar_enter, .changed = bar_changed, .draw = bar_draw,
};
