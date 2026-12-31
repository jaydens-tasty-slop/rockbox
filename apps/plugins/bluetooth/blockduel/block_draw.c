/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "block_draw.h"

/* Rockblox's colours, the middle one of each; ours are a little softer */
static const ui_color figure_colors[] = {
    0x22C8D8, 0xE8503A, 0x4CC45A, 0x5A78F0, 0xF0C030, 0xC860D8, 0xB8BCC4,
    [WELL_RUBBLE] = 0x6A6E78,
};

void draw_block(struct rect square, int figure, bool ghost)
{
    ui_color color = figure_colors[figure];

    if (ghost)
    {
        ui_outline_round(square, 1, 1,
                         ui_mix(color, ui_colors.surface, 50));
        return;
    }
    ui_fill(square, ui_mix(color, 0x000000, 35));       /* the shadow */
    square.w--;
    square.h--;
    ui_fill(square, color);
    ui_fill((struct rect) { square.x, square.y, square.w, 1 },
            ui_mix(color, 0xFFFFFF, 45));
    ui_fill((struct rect) { square.x, square.y, 1, square.h },
            ui_mix(color, 0xFFFFFF, 45));
}

void draw_piece(const struct piece *piece, int x, int y, int size, bool ghost)
{
    for (int i = 0; i < FIGURE_BLOCKS; i++)
    {
        int column, row;
        piece_square(piece, i, &column, &row);
        draw_block((struct rect) { x + column * size, y + row * size, size,
                                   size }, piece->figure, ghost);
    }
}

void draw_preview(struct rect r, int figure, int size)
{
    struct piece piece = { .figure = figure };
    int left = 9, right = -9, bottom = 0;

    for (int i = 0; i < FIGURE_BLOCKS; i++)
    {
        int x, y;
        piece_square(&piece, i, &x, &y);
        left = MIN(left, x);
        right = MAX(right, x);
        bottom = MAX(bottom, y);
    }
    draw_piece(&piece, rect_mid_x(r) - (left + right + 1) * size / 2,
               rect_mid_y(r) - (bottom + 1) * size / 2, size, false);
}

void draw_small_well(struct rect r, const uint8_t *bits)
{
    int size = MIN(r.w / WELL_WIDTH, r.h / WELL_HEIGHT);
    struct rect well = rect_centered(r, size * WELL_WIDTH, size * WELL_HEIGHT);

    ui_fill(well, ui_colors.surface);
    for (int i = 0; i < WELL_WIDTH * WELL_HEIGHT; i++)
    {
        int x = i % WELL_WIDTH, y = i / WELL_WIDTH;
        if (well_packed_square(bits, x, y))
            ui_fill((struct rect) { well.x + x * size, well.y + y * size,
                                    size, size }, ui_colors.text_dim);
    }
}
