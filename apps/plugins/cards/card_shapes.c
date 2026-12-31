/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_shapes.h"

enum part_kind { PART_BAR, PART_DISC, PART_RING, PART_TRIANGLE, PART_BOX };

/* A line with round ends */
#define BAR(color, x0, y0, x1, y1, width) \
    { PART_BAR, SHAPE_##color, x0, y0, x1, y1, width, 0 }
#define DISC(color, x, y, radius) \
    { PART_DISC, SHAPE_##color, x, y, radius, 0, 0, 0 }
/* The radius is to the middle of the line */
#define RING(color, x, y, radius, width) \
    { PART_RING, SHAPE_##color, x, y, radius, 0, width, 0 }
#define TRIANGLE(color, x0, y0, x1, y1, x2, y2) \
    { PART_TRIANGLE, SHAPE_##color, x0, y0, x1, y1, x2, y2 }
#define BOX(color, left, top, right, bottom) \
    { PART_BOX, SHAPE_##color, left, top, right, bottom, 0, 0 }

#define SHAPE(width, parts) \
    { parts, sizeof(parts) / sizeof(parts[0]), width }

/* ---- the suits ---- */

static const struct shape_part spade[] = {
    TRIANGLE(INK, 50, 2, 7, 52, 93, 52),
    DISC(INK, 27, 60, 24),
    DISC(INK, 73, 60, 24),
    BOX(INK, 30, 50, 70, 66),
    TRIANGLE(INK, 50, 50, 30, 98, 70, 98),
};

static const struct shape_part heart[] = {
    DISC(INK, 27, 31, 25),
    DISC(INK, 73, 31, 25),
    TRIANGLE(INK, 27, 30, 73, 30, 50, 95),
    TRIANGLE(INK, 7, 46, 93, 46, 50, 95),
};

static const struct shape_part club[] = {
    DISC(INK, 50, 25, 23),
    DISC(INK, 25, 61, 23),
    DISC(INK, 75, 61, 23),
    BOX(INK, 40, 40, 60, 66),
    TRIANGLE(INK, 50, 44, 30, 98, 70, 98),
};

static const struct shape_part diamond[] = {
    TRIANGLE(INK, 50, 1, 7, 50, 93, 50),
    TRIANGLE(INK, 50, 99, 7, 50, 93, 50),
};

const struct shape suit_shapes[SUITS] = {
    [SPADES] = SHAPE(100, spade),
    [HEARTS] = SHAPE(100, heart),
    [CLUBS] = SHAPE(100, club),
    [DIAMONDS] = SHAPE(100, diamond),
};

/* ---- the ranks: letters and digits of their own, drawn with one pen ---- */

#define PEN 17
#define STROKE(x0, y0, x1, y1) BAR(INK, x0, y0, x1, y1, PEN)

static const struct shape_part ace[] = {
    STROKE(9, 91, 35, 9), STROKE(35, 9, 61, 91), STROKE(18, 64, 52, 64),
};
static const struct shape_part two[] = {
    STROKE(10, 28, 17, 13), STROKE(17, 13, 34, 9), STROKE(34, 9, 50, 15),
    STROKE(50, 15, 55, 30), STROKE(55, 30, 47, 47), STROKE(47, 47, 10, 91),
    STROKE(10, 91, 57, 91),
};
static const struct shape_part three[] = {
    STROKE(11, 9, 55, 9), STROKE(55, 9, 31, 40), STROKE(31, 40, 49, 47),
    STROKE(49, 47, 56, 65), STROKE(56, 65, 49, 84), STROKE(49, 84, 31, 91),
    STROKE(31, 91, 10, 83),
};
static const struct shape_part four[] = {
    STROKE(44, 91, 44, 9), STROKE(44, 9, 9, 67), STROKE(9, 67, 59, 67),
};
static const struct shape_part five[] = {
    STROKE(53, 9, 15, 9), STROKE(15, 9, 12, 44), STROKE(12, 44, 32, 39),
    STROKE(32, 39, 50, 47), STROKE(50, 47, 57, 65), STROKE(57, 65, 49, 84),
    STROKE(49, 84, 30, 91), STROKE(30, 91, 10, 84),
};
static const struct shape_part six[] = {
    RING(INK, 34, 67, 24, PEN),
    STROKE(47, 9, 24, 30), STROKE(24, 30, 10, 62),
};
static const struct shape_part seven[] = {
    STROKE(9, 9, 57, 9), STROKE(57, 9, 27, 91),
};
static const struct shape_part eight[] = {
    RING(INK, 34, 28, 19, PEN),
    RING(INK, 34, 68, 24, PEN),
};
static const struct shape_part nine[] = {
    RING(INK, 34, 33, 24, PEN),
    STROKE(58, 38, 44, 70), STROKE(44, 70, 21, 91),
};
static const struct shape_part ten[] = {
    STROKE(9, 21, 20, 9), STROKE(20, 9, 20, 91),
    STROKE(47, 32, 53, 14), STROKE(53, 14, 66, 9), STROKE(66, 9, 79, 14),
    STROKE(79, 14, 85, 32), STROKE(85, 32, 85, 68), STROKE(85, 68, 79, 86),
    STROKE(79, 86, 66, 91), STROKE(66, 91, 53, 86), STROKE(53, 86, 47, 68),
    STROKE(47, 68, 47, 32),
};
static const struct shape_part jack[] = {
    STROKE(50, 9, 50, 68), STROKE(50, 68, 43, 86), STROKE(43, 86, 28, 91),
    STROKE(28, 91, 14, 84), STROKE(14, 84, 9, 69),
};
static const struct shape_part queen[] = {
    STROKE(9, 34, 17, 15), STROKE(17, 15, 36, 9), STROKE(36, 9, 55, 15),
    STROKE(55, 15, 63, 34), STROKE(63, 34, 63, 66), STROKE(63, 66, 55, 85),
    STROKE(55, 85, 36, 91), STROKE(36, 91, 17, 85), STROKE(17, 85, 9, 66),
    STROKE(9, 66, 9, 34), STROKE(42, 67, 65, 91),
};
static const struct shape_part king[] = {
    STROKE(10, 9, 10, 91), STROKE(57, 9, 12, 57), STROKE(28, 42, 59, 91),
};

const struct shape rank_shapes[RANKS] = {
    SHAPE(70, ace), SHAPE(67, two), SHAPE(66, three), SHAPE(68, four),
    SHAPE(66, five), SHAPE(67, six), SHAPE(66, seven), SHAPE(68, eight),
    SHAPE(67, nine), SHAPE(94, ten), SHAPE(60, jack), SHAPE(74, queen),
    SHAPE(68, king),
};

/* ---- the court: head and shoulders ---- */

static const struct shape_part jack_figure[] = {
    DISC(INK, 50, 118, 46),           /* shoulders */
    TRIANGLE(GOLD, 36, 76, 64, 76, 50, 96),
    DISC(SKIN, 50, 54, 21),
    DISC(INK, 50, 36, 25),            /* a flat cap */
    BOX(NONE, 20, 0, 80, 14),
    BOX(INK, 20, 36, 80, 46),
    BAR(GOLD, 66, 34, 86, 6, 11),     /* and its feather */
};

static const struct shape_part queen_figure[] = {
    DISC(INK, 50, 54, 31),            /* hair */
    BOX(INK, 19, 54, 81, 82),
    DISC(INK, 50, 122, 48),
    DISC(GOLD, 50, 82, 9),
    DISC(SKIN, 50, 56, 20),
    BAR(GOLD, 26, 32, 74, 32, 10),    /* a tiara */
    DISC(GOLD, 27, 22, 7),
    DISC(GOLD, 50, 15, 10),
    DISC(GOLD, 73, 22, 7),
};

static const struct shape_part king_figure[] = {
    DISC(INK, 50, 122, 52),
    DISC(NONE, 50, 66, 25),           /* a white beard */
    TRIANGLE(NONE, 26, 70, 74, 70, 50, 98),
    DISC(SKIN, 50, 52, 21),
    BAR(NONE, 40, 66, 60, 66, 9),
    BOX(GOLD, 25, 24, 75, 40),        /* crown */
    TRIANGLE(GOLD, 25, 26, 25, 2, 46, 26),
    TRIANGLE(GOLD, 34, 26, 50, 0, 66, 26),
    TRIANGLE(GOLD, 75, 26, 75, 2, 54, 26),
};

const struct shape court_shapes[RANKS - JACK] = {
    SHAPE(100, jack_figure), SHAPE(100, queen_figure),
    SHAPE(100, king_figure),
};

/* ---- is a point in a part? In sixteenths of a unit ---- */

#define FINE 16

static bool in_disc(int dx, int dy, int radius)
{
    return dx * dx + dy * dy <= radius * radius;
}

static bool in_ring(int dx, int dy, int radius, int width)
{
    return in_disc(dx, dy, radius + width / 2) &&
           !in_disc(dx, dy, radius - width / 2);
}

static bool in_bar(const struct shape_part *part, int x, int y)
{
    int x0 = part->x0 * FINE, y0 = part->y0 * FINE;
    int along_x = part->x1 * FINE - x0, along_y = part->y1 * FINE - y0;
    int length = along_x * along_x + along_y * along_y;
    int dot = (x - x0) * along_x + (y - y0) * along_y;
    int radius = part->x2 * FINE / 2;

    if (length > 0 && dot > 0) {
        if (dot > length)
            dot = length;
        x0 += (int)((int64_t)along_x * dot / length);
        y0 += (int)((int64_t)along_y * dot / length);
    }
    return in_disc(x - x0, y - y0, radius);
}

/* Which side of the line from a to b the point is on */
static int side(int ax, int ay, int bx, int by, int x, int y)
{
    return (bx - ax) * FINE * (y - ay * FINE) -
           (by - ay) * FINE * (x - ax * FINE);
}

static bool in_triangle(const struct shape_part *part, int x, int y)
{
    int a = side(part->x0, part->y0, part->x1, part->y1, x, y);
    int b = side(part->x1, part->y1, part->x2, part->y2, x, y);
    int c = side(part->x2, part->y2, part->x0, part->y0, x, y);

    return (a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0);
}

static bool in_part(const struct shape_part *part, int x, int y)
{
    switch (part->kind) {
    case PART_BAR:
        return in_bar(part, x, y);
    case PART_DISC:
        return in_disc(x - part->x0 * FINE, y - part->y0 * FINE,
                       part->x1 * FINE);
    case PART_RING:
        return in_ring(x - part->x0 * FINE, y - part->y0 * FINE,
                       part->x1 * FINE, part->x2 * FINE);
    case PART_TRIANGLE:
        return in_triangle(part, x, y);
    default:
        return x >= part->x0 * FINE && x < part->x1 * FINE &&
               y >= part->y0 * FINE && y < part->y1 * FINE;
    }
}

static int color_at(const struct shape *shape, int x, int y)
{
    for (int i = shape->part_count - 1; i >= 0; i--)
        if (in_part(&shape->parts[i], x, y))
            return shape->parts[i].color;
    return SHAPE_NONE;
}

/* ---- pixels ---- */

#define SAMPLES 4               /* across and down each pixel */

/* The two colours that most of the samples have */
static struct shape_pixel mix_samples(const int *counts)
{
    int most = SHAPE_NONE, second = -1;

    for (int color = SHAPE_INK; color <= SHAPE_SKIN; color++)
        if (counts[color] > counts[most])
            most = color;
    for (int color = SHAPE_NONE; color <= SHAPE_SKIN; color++)
        if (color != most && (second < 0 || counts[color] > counts[second]))
            second = color;
    return (struct shape_pixel){
        .color = most, .under = second,
        .share = 15 * counts[most] / (counts[most] + counts[second]),
    };
}

static struct shape_pixel sample_pixel(const struct shape *shape, int height,
                                       int x, int y)
{
    int counts[SHAPE_SKIN + 1] = { 0 };
    int steps = 2 * SAMPLES * height;           /* half sample steps */

    for (int i = 0; i < SAMPLES * SAMPLES; i++) {
        int across = 2 * (x * SAMPLES + i % SAMPLES) + 1;
        int down = 2 * (y * SAMPLES + i / SAMPLES) + 1;
        counts[color_at(shape, across * 100 * FINE / steps,
                        down * 100 * FINE / steps)]++;
    }
    return mix_samples(counts);
}

void shape_rasterize(const struct shape *shape, int height,
                     struct shape_pixel *pixels)
{
    int width = shape_width(shape, height);

    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            *pixels++ = sample_pixel(shape, height, x, y);
}
