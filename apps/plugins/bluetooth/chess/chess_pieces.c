/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Chess pieces drawn as outlines in a 100 x 100 box, at any size */
#include "plugin.h"
#include "../multiplayer/mp_board.h"
#include "chess_model.h"
#include "chess_pieces.h"

#define CORNERS_MAX 24
#define BOX         100
#define FIXED       16          /* the box's units in sixteenths */

struct outline { const uint8_t *xy; int corners; };
struct ball { uint8_t x, y, radius; };

struct piece_art
{
    struct outline outlines[2];
    struct ball balls[5];
    int outline_count, ball_count;
};

static const uint8_t pawn[] = { 34, 50, 66, 50, 60, 58, 66, 72, 76, 88,
                                24, 88, 34, 72, 40, 58 };
static const uint8_t rook[] = { 22, 88, 78, 88, 76, 78, 68, 74, 66, 42, 74, 36,
    74, 16, 62, 16, 62, 24, 56, 24, 56, 16, 44, 16, 44, 24, 38, 24, 38, 16,
    26, 16, 26, 36, 34, 42, 32, 74, 24, 78 };
static const uint8_t knight[] = { 26, 88, 78, 88, 76, 74, 70, 62, 74, 42,
    68, 26, 56, 16, 50, 8, 46, 18, 36, 22, 22, 42, 18, 54, 26, 60, 36, 54,
    46, 46, 48, 52, 32, 72, 28, 78 };
static const uint8_t bishop[] = { 50, 18, 64, 34, 66, 48, 58, 60, 64, 66,
    60, 72, 74, 88, 26, 88, 40, 72, 36, 66, 42, 60, 34, 48, 36, 34 };
static const uint8_t queen[] = { 26, 88, 74, 88, 72, 74, 84, 30, 68, 54,
    64, 22, 56, 50, 50, 16, 44, 50, 36, 22, 32, 54, 16, 30, 28, 74 };
static const uint8_t king[] = { 24, 88, 76, 88, 72, 74, 82, 46, 68, 38,
    56, 46, 54, 32, 46, 32, 44, 46, 32, 38, 18, 46, 28, 74 };
static const uint8_t cross[] = { 46, 4, 54, 4, 54, 12, 62, 12, 62, 20, 54, 20,
    54, 30, 46, 30, 46, 20, 38, 20, 38, 12, 46, 12 };

#define OUTLINE(points) { points, sizeof(points) / 2 }

static const struct piece_art art[] = {
    [CHESS_PAWN] = { { OUTLINE(pawn) }, { { 50, 32, 15 } }, 1, 1 },
    [CHESS_KNIGHT] = { { OUTLINE(knight) }, { { 0 } }, 1, 0 },
    [CHESS_BISHOP] = { { OUTLINE(bishop) }, { { 50, 12, 6 } }, 1, 1 },
    [CHESS_ROOK] = { { OUTLINE(rook) }, { { 0 } }, 1, 0 },
    [CHESS_QUEEN] = { { OUTLINE(queen) }, { { 16, 28, 5 }, { 36, 20, 5 },
                      { 50, 14, 5 }, { 64, 20, 5 }, { 84, 28, 5 } }, 1, 5 },
    [CHESS_KING] = { { OUTLINE(king), OUTLINE(cross) }, { { 0 } }, 2, 0 },
};

/* A point of the box in r, in pixels */
static int across(struct rect r, int units)
{
    return r.x + units * r.w / BOX;
}

static int down(struct rect r, int units)
{
    return r.y + units * r.h / BOX;
}

static void sort(int *values, int count)
{
    for (int i = 1; i < count; i++)
        for (int j = i; j > 0 && values[j - 1] > values[j]; j--)
        {
            int value = values[j];
            values[j] = values[j - 1];
            values[j - 1] = value;
        }
}

/* Where a pixel row's middle crosses the outline's edges, in FIXED units */
static int crossings(const struct outline *outline, int level, int *found)
{
    int count = 0;

    for (int i = 0; i < outline->corners; i++)
    {
        int j = (i + 1) % outline->corners;
        int x0 = outline->xy[2 * i] * FIXED, y0 = outline->xy[2 * i + 1] * FIXED;
        int x1 = outline->xy[2 * j] * FIXED, y1 = outline->xy[2 * j + 1] * FIXED;

        if ((y0 <= level) != (y1 <= level) && count < CORNERS_MAX)
            found[count++] = x0 + (level - y0) * (x1 - x0) / (y1 - y0);
    }
    sort(found, count);
    return count;
}

static void fill_outline(struct rect r, const struct outline *outline,
                         ui_color color)
{
    int found[CORNERS_MAX];

    for (int y = r.y; y < rect_bottom(r); y++)
    {
        int level = ((y - r.y) * 2 + 1) * BOX * FIXED / (2 * r.h);
        int count = crossings(outline, level, found);

        for (int i = 0; i + 1 < count; i += 2)
        {
            int left = r.x + (found[i] * r.w + BOX * FIXED / 2) / (BOX * FIXED);
            int right = r.x + (found[i + 1] * r.w + BOX * FIXED / 2)
                              / (BOX * FIXED);

            if (right > left)
                ui_fill((struct rect) { left, y, right - left, 1 }, color);
        }
    }
}

static void edge_outline(struct rect r, const struct outline *outline,
                         ui_color color)
{
    for (int i = 0; i < outline->corners; i++)
    {
        int j = (i + 1) % outline->corners;

        ui_line(across(r, outline->xy[2 * i]), down(r, outline->xy[2 * i + 1]),
                across(r, outline->xy[2 * j]), down(r, outline->xy[2 * j + 1]),
                1, color);
    }
}

void chess_draw_piece(struct rect r, uint8_t piece)
{
    const struct piece_art *drawing = &art[CHESS_KIND(piece)];
    bool black = piece & CHESS_BLACK;
    ui_color fill = black ? mp_board_dark_piece() : mp_board_light_piece();
    ui_color edge = ui_mix(fill, black ? 0xFFFFFF : 0x000000, black ? 30 : 70);

    if (CHESS_KIND(piece) == CHESS_NONE)
        return;
    for (int i = 0; i < drawing->ball_count; i++)
    {
        const struct ball *ball = &drawing->balls[i];
        int radius = MAX(1, ball->radius * r.w / BOX);

        ui_circle(across(r, ball->x), down(r, ball->y), radius, edge);
        ui_circle(across(r, ball->x), down(r, ball->y), radius - 1, fill);
    }
    for (int i = 0; i < drawing->outline_count; i++)
        fill_outline(r, &drawing->outlines[i], fill);
    for (int i = 0; i < drawing->outline_count; i++)
        edge_outline(r, &drawing->outlines[i], edge);
    if (CHESS_KIND(piece) == CHESS_KNIGHT)
        ui_circle(across(r, 54), down(r, 30), MAX(1, r.w / 24), edge);
    if (CHESS_KIND(piece) == CHESS_BISHOP)
        ui_line(across(r, 58), down(r, 30), across(r, 48), down(r, 44), 1, edge);
}
