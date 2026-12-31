/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A flower with a petal for each of the twelve notes, for pleasure. A petal
 * is as long as its note is loud, so a chord opens the same petals in every
 * octave. */
#include "spectrum.h"
#include "level.h"
#include "palette.h"
#include "plot.h"
#include "sine.h"
#include "views.h"

#define OPEN            255             /* how far a petal can be */
#define LIVELY          200             /* tenths of a decibel: a note this
                                         * much under the loudest is closed */
#define QUIETEST        (-560)          /* all closed... */
#define FULLEST         (-200)          /* ...and as open as they go */

static uint8_t petals[NOTES];
static int heart;                       /* 0..OPEN, the loudest note */

struct flower { struct rect square; int x, y, radius; };

static struct flower flower_in(struct rect area)
{
    int size = MIN(area.w, area.h);
    struct rect square = rect_centered(area, size, size);

    return (struct flower){
        .square = square, .x = rect_mid_x(square), .y = rect_mid_y(square),
        .radius = size / 2 - ui_metrics.text - ui_metrics.gap / 2,
    };
}

/* ---- listening ---- */

static int loudest_of(const int16_t levels[NOTES])
{
    int loudest = SILENCE;

    for (int i = 0; i < NOTES; i++)
        loudest = MAX(loudest, levels[i]);
    return loudest;
}

/* Open quickly, close slowly */
static int moved(int from, int to, int elapsed)
{
    int opening = OPEN * elapsed / (HZ / 8);
    int closing = OPEN * elapsed / (HZ * 3 / 4);

    return ui_clamp(to, from - closing, from + opening);
}

static void bloom_update(struct rect area, int elapsed)
{
    int16_t levels[NOTES];
    bool changed = false;

    spectrum_update();
    spectrum_notes(levels);

    /* the whole flower is smaller when the music is quiet */
    int loudest = loudest_of(levels);
    int size = MAX(MIN(loudest, FULLEST) - QUIETEST, 0) * OPEN /
               (FULLEST - QUIETEST);
    int new_heart = moved(heart, size, elapsed);
    changed = new_heart != heart;
    heart = new_heart;

    for (int i = 0; i < NOTES; i++) {
        int near = MAX(levels[i] - (loudest - LIVELY), 0);
        int target = loudest > QUIETEST ? near * size / LIVELY : 0;
        int petal = moved(petals[i], target, elapsed);
        changed |= petal != petals[i];
        petals[i] = petal;
    }
    if (changed)
        show_changed(flower_in(area).square);
}

/* ---- drawing ---- */

static int note_angle(int note)
{
    return note * FULL_TURN / NOTES;
}

static int across(const struct flower *flower, int angle, int distance)
{
    return UI_SUBPIXELS(flower->x) + sine(angle) * distance / SINE_ONE;
}

static int down(const struct flower *flower, int angle, int distance)
{
    return UI_SUBPIXELS(flower->y) - cosine(angle) * distance / SINE_ONE;
}

/* Longer and wider as it opens. `share` percent of its width. */
static void draw_petal(const struct flower *flower, int note, int share,
                       ui_color color)
{
    int angle = note_angle(note), radius = UI_SUBPIXELS(flower->radius);
    int width = radius * (6 + petals[note] * 22 / OPEN) / 100;
    int start = radius * 24 / 100;
    int end = start + (radius - start - width / 2) * petals[note] / OPEN;

    ui_line_sub(across(flower, angle, start), down(flower, angle, start),
                across(flower, angle, end), down(flower, angle, end),
                width * share / 100, color, 255);
}

static void draw_name(const struct flower *flower, int note)
{
    static const char *const names[NOTES] = {
        "C", "", "D", "", "E", "F", "", "G", "", "A", "", "B",
    };
    int angle = note_angle(note), height = ui_metrics.text;
    int distance = UI_SUBPIXELS(flower->radius + (height + ui_metrics.gap) / 2);

    ui_text((struct rect){ across(flower, angle, distance) / 16 - height,
                           down(flower, angle, distance) / 16 - height / 2,
                           2 * height, height },
            names[note], ui_mix(ui_colors.text_dim, ui_colors.text,
                                petals[note] * 100 / OPEN), UI_CENTER);
}

static void bloom_draw(struct rect area)
{
    struct flower flower = flower_in(area);
    int position = heart * FULL_POSITION / OPEN;

    if (!ui_visible(flower.square))
        return;
    for (int i = 0; i < NOTES; i++) {
        ui_color color = palette_bar(petals[i] * FULL_POSITION * 8 / 10 /
                                     OPEN);
        draw_name(&flower, i);
        draw_petal(&flower, i, 100, color);
        draw_petal(&flower, i, 30, ui_mix(color, palette_second(), 60));
    }
    ui_circle_sub(UI_SUBPIXELS(flower.x), UI_SUBPIXELS(flower.y),
                  UI_SUBPIXELS(flower.radius) * (12 + heart * 6 / OPEN) / 100,
                  palette_bar(400 + position / 2), 255);
}

static void bloom_enter(struct rect area)
{
    (void)area;
    memset(petals, 0, sizeof(petals));
    heart = 0;
}

const struct view bloom_view = {
    .name = "Bloom", .title = VISUALIZER_BLOOM, .style_count = 1,
    .enter = bloom_enter, .update = bloom_update, .draw = bloom_draw,
};
