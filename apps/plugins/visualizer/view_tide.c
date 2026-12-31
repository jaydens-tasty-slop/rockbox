/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Hills that roll out from the middle, for pleasure. Each hill is a part of
 * the sound, the treble far away and the bass in front, and its outline is how loud that part has
 * been: what is heard now is in the middle, and moves outwards. The disc over
 * them grows with the whole sound. */
#include "spectrum.h"
#include "level.h"
#include "palette.h"
#include "plot.h"
#include "sine.h"
#include "view_memory.h"
#include "views.h"

#define STEPS           40              /* from the middle to the edge */
#define KEPT            (STEPS + 5)     /* smoothing looks beyond the edge */
#define LIVELY          300             /* tenths of a decibel: this much
                                         * under the loudest is flat */

/* How loud each hill's part was, 0..255. The first is what is heard now and
 * still changes, and then one for each step of the way out. */
static uint8_t flow[HILLS][KEPT];
static int step_ticks;                  /* since the last step */
/* The loudest each part was lately, so that quiet music moves too */
static int loudest[HILLS];
static int16_t (*const outline)[HALF_WIDTH + 1] = view_memory.tide.outline;
static int16_t (*const rest)[HALF_WIDTH + 1] = view_memory.tide.rest;
static int disc_radius;                 /* 1/16 px */

static int ticks_a_step(void)
{
    static const uint8_t ticks[] = { 6, 4, 2 };

    return ticks[options.values[OPTION_SPEED]];
}

/* ---- listening ---- */

/* A level as 0..255 between LIVELY under the loudest and the loudest */
static int liveliness(int hill, int level, int elapsed)
{
    const int quietest = -600;

    loudest[hill] = MAX(loudest[hill] - 30 * elapsed / HZ, quietest);
    loudest[hill] = MAX(loudest[hill], level);
    return MAX(level - (loudest[hill] - LIVELY), 0) * 255 / LIVELY;
}

static void listen(int elapsed)
{
    int16_t levels[HILLS];

    spectrum_update();
    spectrum_octave_bands(levels, HILLS);
    for (int i = 0; i < HILLS; i++) {
        int now = liveliness(i, levels[HILLS - 1 - i], elapsed);
        int highest = flow[i][0] + 255 * elapsed / (HZ / 10);
        int lowest = flow[i][0] - 255 * elapsed / (HZ / 2);
        flow[i][0] = ui_clamp(now, lowest, highest);
    }
}

/* Move a hill out by so many steps. What was heard between the last frame and
 * this one is taken to be on the line between the two. */
static void move_outwards(uint8_t *steps, int count)
{
    int now = steps[0], before = steps[1];

    memmove(steps + count, steps, KEPT - count);
    for (int i = 0; i < count; i++)
        steps[i + 1] = now + (before - now) * i / count;
    steps[0] = now;
}

/* ---- outlines ---- */

/* The height of a hill where there is no sound, with a gentle shape of its
 * own; 1/16 px */
static int rest_height(struct rect area, int hill, int from_middle)
{
    int y = area.y + area.h * (50 + hill * 10) / 100;
    int wave = sine(from_middle * (150 + hill * 40) + hill * 20000);

    return UI_SUBPIXELS(y) + wave * area.h / 4 / SINE_ONE;
}

static int smoothed(const uint8_t *steps, int index)
{
    int near = steps[MAX(index - 1, 0)] + steps[index + 1];
    int far = steps[MAX(index - 2, 0)] + steps[index + 2];

    return (far + 4 * near + 6 * steps[index]) / 16;
}

/* How loud it was at a distance from the middle, 0..255 */
static int flow_at(int hill, int from_middle)
{
    int moved = step_ticks * 256 / ticks_a_step();
    int place = from_middle * STEPS * 256 / HALF_WIDTH + 256 - moved;
    int index = place / 256, share = place % 256;
    int near = smoothed(flow[hill], index);
    int far = smoothed(flow[hill], index + 1);

    return near + (far - near) * share / 256;
}

/* Returns the rows that change */
static struct rect make_outline(struct rect area, int hill)
{
    int highest = INT_MAX, lowest = 0;

    for (int i = 0; i <= area.w / 2; i++) {
        /* lower towards the edges */
        int fading = 256 - 90 * i / HALF_WIDTH;
        int rise = flow_at(hill, i) * fading / 256 * area.h / 4 / 16;
        int height = rest[hill][i] - rise;

        if (height == outline[hill][i])
            continue;
        highest = MIN(highest, MIN(height, outline[hill][i]));
        lowest = MAX(lowest, MAX(height, outline[hill][i]));
        outline[hill][i] = height;
    }
    if (highest > lowest)
        return (struct rect){ 0 };
    return plot_rows(area, highest, lowest + UI_SUBPIXELS(2));
}

/* ---- the disc ---- */

static int disc_x(struct rect area) { return rect_mid_x(area); }
static int disc_y(struct rect area) { return area.y + area.h * 27 / 100; }

static void update_disc(struct rect area)
{
    int sound = (flow[HILLS - 1][0] * 2 + flow[2][0]) / 3;
    int size = MIN(area.w, area.h);
    int radius = UI_SUBPIXELS(size) * (90 + sound * 60 / 255) / 1000;
    int reach = MAX(radius, disc_radius) * 3 / 2 / 16 + 2;

    if (radius == disc_radius)
        return;
    disc_radius = radius;
    show_changed((struct rect){ disc_x(area) - reach, disc_y(area) - reach,
                                2 * reach, 2 * reach });
}

static void draw_disc(struct rect area)
{
    int x = UI_SUBPIXELS(disc_x(area)), y = UI_SUBPIXELS(disc_y(area));

    ui_circle_sub(x, y, disc_radius * 3 / 2, palette_first(), 40);
    ui_circle_sub(x, y, disc_radius, palette_second(), 255);
}

/* ---- the view ---- */

/* To the edges of the screen, all of it below */
static struct rect full_width(struct rect area)
{
    return (struct rect){ 0, area.y, LCD_WIDTH, LCD_HEIGHT - area.y };
}

static void tide_enter(struct rect area)
{
    area = full_width(area);
    memset(flow, 0, sizeof(flow));
    step_ticks = 0;
    for (int i = 0; i < HILLS; i++) {
        loudest[i] = SILENCE;
        for (int x = 0; x <= area.w / 2; x++)
            rest[i][x] = rest_height(area, i, x);
        make_outline(area, i);
    }
    update_disc(area);
}

static void tide_update(struct rect area, int elapsed)
{
    struct rect changed = { 0 };

    area = full_width(area);
    listen(elapsed);
    step_ticks += elapsed;
    int steps = MIN(step_ticks / ticks_a_step(), STEPS);
    step_ticks %= ticks_a_step();
    for (int i = 0; i < HILLS; i++) {
        if (steps)
            move_outwards(flow[i], steps);
        plot_join(&changed, make_outline(area, i));
    }
    show_changed(changed);
    update_disc(area);
}

/* The colours are the same for a whole picture */
static struct { ui_color body, rim; } hill_colors[HILLS];

static void choose_colors(void)
{
    for (int i = 0; i < HILLS; i++) {
        hill_colors[i].body = palette_heat(560 - i * 90);
        hill_colors[i].rim = ui_mix(hill_colors[i].body, palette_second(),
                                    45);
    }
}

/* From the farthest hill to the nearest, each down to where the next one has
 * begun, and the nearest down to `ground` */
static void draw_column(struct rect area, int x, int ground)
{
    int from_middle = abs(x - rect_mid_x(area));

    for (int i = 0; i < HILLS; i++) {
        int top = outline[i][from_middle];
        int bottom = i < HILLS - 1
                     ? outline[i + 1][from_middle] + UI_SUBPIXELS(1)
                     : UI_SUBPIXELS(ground);
        plot_bar(x, 1, top, bottom, hill_colors[i].body);
        plot_bar(x, 1, top, top + UI_SUBPIXELS(3) / 2, hill_colors[i].rim);
    }
}

/* The row from which on there is only the nearest hill */
static int ground_row(struct rect area)
{
    int lowest = 0;

    for (int i = 0; i <= area.w / 2; i++)
        lowest = MAX(lowest, outline[HILLS - 1][i]);
    return MIN(lowest / 16 + 3, LCD_HEIGHT);
}

static void tide_draw(struct rect area)
{
    area = full_width(area);
    int ground = ground_row(area);

    choose_colors();
    draw_disc(area);
    for (int x = area.x; x < rect_right(area); x++)
        if (ui_visible((struct rect){ x, area.y, 1, LCD_HEIGHT }))
            draw_column(area, x, ground);
    ui_fill((struct rect){ area.x, ground, area.w, LCD_HEIGHT - ground },
            hill_colors[HILLS - 1].body);
}

const struct view tide_view = {
    .name = "Tide", .title = VISUALIZER_TIDE, .style_count = 1,
    .enter = tide_enter, .update = tide_update, .draw = tide_draw,
};
