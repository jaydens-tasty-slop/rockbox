/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "meters.h"
#include "samples.h"
#include "source.h"
#include "views.h"

#define CLIP_LEVEL      32766           /* the format's last step or so */
#define CLIP_SHOWN      (2 * HZ)
/* The powers of a full-scale sine's mean and of its peak */
#define MEAN_BITS       29
#define PEAK_BITS       30

static struct meter meters[CHANNELS];

static const struct meter_face *face(void)
{
    static const struct meter_face *const faces[] = { &dial_face, &bar_face };

    return faces[view_style(VIEW_METERS)];
}

/* ---- measuring ---- */

/* Move the mean towards the new one, in about the time the user chose */
static void follow(struct meter *meter, int64_t mean, int elapsed)
{
    static const uint8_t reaction_ticks[] = { 20, 8, 3 };
    int reaction = reaction_ticks[options.values[OPTION_SPEED]];

    meter->mean += (mean - meter->mean) * elapsed / (elapsed + reaction);
    meter->level = level_of_power(meter->mean, MEAN_BITS);
}

static void update_meter(struct meter *meter, const struct loudness *loudness,
                         int count, int elapsed)
{
    int64_t peak = loudness->peak;

    follow(meter, loudness->squares / count, elapsed);
    falling_level_update(&meter->peak, level_of_power(peak * peak, PEAK_BITS),
                         elapsed);
    meter->clipped = peak >= CLIP_LEVEL
                     ? CLIP_SHOWN : MAX(meter->clipped - elapsed, 0);
}

/* ---- */

const char *meter_name(int channel)
{
    static const char *const names[] = { "L", "R" };

    return names[channel];
}

void meter_peak_text(const struct meter *meter, char *text, size_t size)
{
    int level = meter->peak.peak;

    if (level <= SILENCE)
        rb->snprintf(text, size, "-");
    else
        rb->snprintf(text, size, "%s%d.%d dB", level < 0 ? "-" : "",
                     abs(level) / 10, abs(level) % 10);
}

ui_color meter_peak_color(const struct meter *meter)
{
    return meter->clipped ? ui_colors.negative : ui_colors.text;
}

/* ---- the view ---- */

static struct rect meter_area(struct rect area, int channel)
{
    if (face() == &dial_face)
        return rect_row(area, channel, CHANNELS, ui_metrics.gap);
    return rect_column(area, channel, CHANNELS, ui_metrics.gap);
}

static void meters_enter(struct rect area)
{
    struct loudness before[CHANNELS];

    (void)area;
    samples_take_loudness(before);      /* what came until now is old */
    for (int i = 0; i < CHANNELS; i++) {
        meters[i] = (struct meter){ .level = SILENCE };
        falling_level_reset(&meters[i].peak);
    }
    face()->enter();
}

static void meters_update(struct rect area, int elapsed)
{
    struct loudness loudness[CHANNELS];
    int count = samples_take_loudness(loudness);

    if (count == 0)                     /* the sound comes in blocks */
        return;
    for (int i = 0; i < CHANNELS; i++) {
        update_meter(&meters[i], &loudness[i], count, elapsed);
        face()->changed(meter_area(area, i), i, &meters[i]);
    }
}

static void meters_draw(struct rect area)
{
    for (int i = 0; i < CHANNELS; i++)
        face()->draw(meter_area(area, i), i, &meters[i]);
}

static const ui_text_id styles[] = { VISUALIZER_NEEDLES, VISUALIZER_BARS };

const struct view meters_view = {
    .name = "Meters", .title = VISUALIZER_METERS,
    .styles = styles, .style_count = ARRAYLEN(styles),
    .enter = meters_enter, .update = meters_update, .draw = meters_draw,
};
