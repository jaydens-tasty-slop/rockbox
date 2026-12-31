/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The picture of the beat: a light hops along the bar and lands on each beat
 * as it is heard. The eye sees the landing coming, as with a conductor's
 * hand. After the last beat it leaves at the right and comes in at the left. */
#include "beat.h"

#define FLASH_PHASE  (PHASE_ONE / 3)    /* how long a landing glows */
#define TRAIL        3                  /* fainter lights behind it */
#define TRAIL_PHASE  (PHASE_ONE / 13)   /* between them */
#define FULL_HOP_MS  700                /* slower beats don't hop higher */

struct stage {
    struct rect air;                    /* where the light flies */
    struct rect floor;                  /* where the beats are marked */
    int columns;                        /* one for each beat */
    int light_radius;
};

/* ---- the flash ---- */

/* 100 at the beat, down to 0 */
static int glow_percent(const struct heard *heard)
{
    int left = FLASH_PHASE - heard->phase;

    if (left <= 0 || heard->beat.strength == BEAT_SILENT)
        return 0;
    return left * 100 / FLASH_PHASE;
}

ui_color stage_background(ui_color at_rest)
{
    struct heard heard;

    if (!engine_heard(&heard))
        return at_rest;
    int glow = glow_percent(&heard);
    if (heard.beat.strength == BEAT_ACCENT)
        return ui_mix(at_rest, ui_colors.accent, glow * 55 / 100);
    return ui_mix(at_rest, ui_colors.text, glow * 18 / 100);
}

/* ---- the beats of the bar ---- */

static int column_middle(const struct stage *stage, int beat)
{
    return stage->floor.x +
           stage->floor.w * (2 * beat + 1) / (2 * stage->columns);
}

/* An accent is a tall mark, a normal beat a low one and a silent beat a ring */
static void draw_mark(const struct stage *stage, int beat, char strength,
                      int glow)
{
    int column = stage->floor.w / stage->columns;
    int width = ui_clamp(column * 6 / 10, 2, stage->floor.h * 2);
    int height = strength == BEAT_ACCENT ? stage->floor.h
                                         : MAX(stage->floor.h * 3 / 10, 2);
    struct rect mark = { column_middle(stage, beat) - width / 2,
                         rect_bottom(stage->floor) - height, width, height };
    ui_color rest = strength == BEAT_ACCENT ? ui_colors.accent
                                            : ui_colors.text_dim;
    int radius = MIN(width, height) / 2;

    if (strength == BEAT_SILENT)
        ui_outline_round(mark, radius, 1, rest);
    else
        ui_fill_round(mark, radius, ui_mix(rest, ui_colors.text, glow));
}

/* Dots after a beat for what is heard before the next */
static void draw_division(const struct stage *stage, int beat, int division,
                          int phase)
{
    int column = stage->floor.w / stage->columns;
    int radius = UI_SMALL ? 1 : 2;

    if (column < (UI_SMALL ? 12 : 24))
        return;
    for (int note = 1; note < division_count(division); note++) {
        int offset = division_offset(division, note);
        int x = column_middle(stage, beat) + column * offset / 12;
        bool heard = phase * 12 >= offset * PHASE_ONE;
        if (x >= rect_right(stage->floor))
            x -= stage->floor.w;
        ui_circle(x, stage->floor.y - radius, radius,
                  heard ? ui_colors.text : ui_colors.outline);
    }
}

static void draw_floor(const struct stage *stage, const struct part *part,
                       const struct heard *heard)
{
    for (int beat = 0; beat < part->beats; beat++) {
        bool now = heard && heard->beat.at.beat == beat;
        draw_mark(stage, beat, part->pattern[beat],
                  now ? glow_percent(heard) : 0);
        draw_division(stage, beat, part->division,
                      now && part->pattern[beat] != BEAT_SILENT
                      ? heard->phase : 0);
    }
}

/* ---- the light ---- */

/* How high the light is in its hop: a thrown thing's curve. A quick beat
 * hops lower, as it would. */
static int height_at(int phase, int highest, int milliseconds)
{
    int hop = ui_clamp(milliseconds * 100 / FULL_HOP_MS, 40, 100);

    return highest * hop / 100 * 4 * phase / PHASE_ONE *
           (PHASE_ONE - phase) / PHASE_ONE;
}

/* The light at a phase of a beat; a phase below 0 is in the hop before */
static void draw_light(const struct stage *stage, const struct heard *heard,
                       int phase, int radius, int opacity)
{
    int left = UI_SUBPIXELS(stage->floor.x);
    int width = UI_SUBPIXELS(stage->floor.w);
    int column = width / stage->columns;
    int ground = UI_SUBPIXELS(rect_bottom(stage->air) - stage->light_radius);
    int highest = UI_SUBPIXELS(stage->air.h - 2 * stage->light_radius);
    int x = column * heard->beat.at.beat + column / 2 +
            column * phase / PHASE_ONE;
    int y = ground - height_at(phase < 0 ? phase + PHASE_ONE : phase, highest,
                               heard->milliseconds);

    x = (x + width) % width;
    ui_circle_sub(left + x, y, UI_SUBPIXELS(radius), ui_colors.text, opacity);
    /* half out at one side, it is half in at the other */
    int reach = UI_SUBPIXELS(radius);
    if (x < reach)
        ui_circle_sub(left + x + width, y, reach, ui_colors.text, opacity);
    else if (x > width - reach)
        ui_circle_sub(left + x - width, y, reach, ui_colors.text, opacity);
}

static void draw_trail(const struct stage *stage, const struct heard *heard)
{
    for (int i = TRAIL; i > 0; i--)
        draw_light(stage, heard, heard->phase - i * TRAIL_PHASE,
                   stage->light_radius * (8 - i) / 8, 130 - 35 * i);
}

/* ---- */

static struct stage lay_out(struct rect r, int beats)
{
    struct stage stage = { .columns = beats };

    /* the light is as large as the room allows, and fits over one beat */
    stage.light_radius = ui_clamp(r.h / 11, 3, 24);
    rect_cut_bottom(&r, ui_metrics.gap);
    stage.floor = rect_cut_bottom(&r, MAX(r.h / 6, 5));
    rect_cut_bottom(&r, UI_SMALL ? 1 : 3);
    rect_cut_top(&r, UI_SMALL ? 2 : 4);
    stage.air = r;
    return stage;
}

void stage_draw(struct rect r)
{
    const struct part *part = metronome_part();
    struct stage stage = lay_out(r, part->beats);
    struct heard heard;
    struct rect previous = ui_clip(r);

    if (engine_heard(&heard)) {
        draw_floor(&stage, part, &heard);
        draw_trail(&stage, &heard);
        draw_light(&stage, &heard, heard.phase, stage.light_radius, 255);
    } else {
        heard = (struct heard){ .beat.at = metronome_position(),
                                .milliseconds = FULL_HOP_MS };
        draw_floor(&stage, part, NULL);
        draw_light(&stage, &heard, 0, stage.light_radius, 255);
    }
    ui_clip_restore(previous);
}
