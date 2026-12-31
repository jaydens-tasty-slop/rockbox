/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The names of notes in large letters, as strokes like the library's
 * numerals. */
#include "tuner.h"

/* A letter is a pen's way through these points in a 100 x 100 box. At LIFT
 * the pen goes on to the next point without drawing; two end the way. */
struct point { signed char x, y; };
#define LIFT        { -1, -1 }
#define MAX_POINTS  20

static const struct point letters[][MAX_POINTS] = {
    ['A' - 'A'] = { { 12, 100 }, { 50, 0 }, { 88, 100 }, LIFT, { 26, 64 },
                    { 74, 64 }, LIFT, LIFT },
    ['B' - 'A'] = { { 18, 48 }, { 54, 48 }, { 68, 44 }, { 76, 35 },
                    { 78, 24 }, { 76, 13 }, { 68, 4 }, { 54, 0 }, { 18, 0 },
                    { 18, 100 }, { 58, 100 }, { 74, 95 }, { 83, 86 },
                    { 86, 74 }, { 83, 62 }, { 74, 52 }, { 54, 48 }, LIFT,
                    LIFT },
    ['C' - 'A'] = { { 87, 18 }, { 77, 7 }, { 64, 1 }, { 52, 0 }, { 37, 4 },
                    { 24, 14 }, { 16, 30 }, { 13, 50 }, { 16, 70 },
                    { 24, 86 }, { 37, 96 }, { 52, 100 }, { 64, 99 },
                    { 77, 93 }, { 87, 82 }, LIFT, LIFT },
    ['D' - 'A'] = { { 16, 0 }, { 16, 100 }, { 46, 100 }, { 63, 96 },
                    { 76, 86 }, { 84, 70 }, { 87, 50 }, { 84, 30 },
                    { 76, 14 }, { 63, 4 }, { 46, 0 }, { 16, 0 }, LIFT, LIFT },
    ['E' - 'A'] = { { 82, 0 }, { 20, 0 }, { 20, 100 }, { 82, 100 }, LIFT,
                    { 20, 48 }, { 74, 48 }, LIFT, LIFT },
    ['F' - 'A'] = { { 82, 0 }, { 22, 0 }, { 22, 100 }, LIFT, { 22, 48 },
                    { 74, 48 }, LIFT, LIFT },
    ['G' - 'A'] = { { 87, 18 }, { 77, 7 }, { 64, 1 }, { 52, 0 }, { 37, 4 },
                    { 24, 14 }, { 16, 30 }, { 13, 50 }, { 16, 70 },
                    { 24, 86 }, { 37, 96 }, { 52, 100 }, { 66, 98 },
                    { 79, 91 }, { 87, 80 }, { 87, 54 }, { 57, 54 }, LIFT,
                    LIFT },
};
static const struct point sharp[] = {
    { 36, 4 }, { 32, 96 }, LIFT, { 68, 4 }, { 64, 96 }, LIFT, { 14, 38 },
    { 88, 30 }, LIFT, { 12, 70 }, { 86, 62 }, LIFT, LIFT,
};
static const struct point flat[] = {
    { 28, 0 }, { 28, 100 }, { 50, 88 }, { 68, 74 }, { 74, 60 }, { 66, 50 },
    { 52, 49 }, { 28, 62 }, LIFT, LIFT,
};

static bool is_lift(struct point point)
{
    return point.x < 0;
}

static void draw_way(struct rect r, const struct point *point, int thickness,
                     ui_color color)
{
    struct ui_stroke strokes[MAX_POINTS];
    int count = 0;

    for (; !is_lift(point[0]) || !is_lift(point[1]); point++) {
        if (is_lift(point[0]) || is_lift(point[1]))
            continue;
        strokes[count++] = (struct ui_stroke){ point[0].x, point[0].y,
                                               point[1].x, point[1].y };
    }
    ui_strokes(r, strokes, count, thickness, color);
}

void draw_note_name(struct rect r, struct note_name name, ui_color color)
{
    char octave[4];
    int height = MIN(r.h, r.w * 3 / 5), side = height * 4 / 10;
    int thickness = MAX(height / 10, 2);
    /* the letter is in the middle; what belongs to it stands at its right */
    struct rect letter = rect_centered(r, height, height);
    struct rect beside = { rect_right(letter) - height / 14, letter.y, side,
                           height };

    draw_way(rect_inset(letter, thickness / 2, thickness / 2),
             letters[name.letter - 'A'], thickness, color);
    struct rect upper = rect_cut_top(&beside, side);
    if (name.accidental)
        draw_way(upper, name.accidental == '#' ? sharp : flat,
                 MAX(thickness * 6 / 10, 1), color);
    rb->snprintf(octave, sizeof(octave), "%d", name.octave);
    ui_digits(rect_cut_bottom(&beside, height * 3 / 10), octave,
              ui_mix(color, ui_colors.background, 35), UI_CENTER);
}
