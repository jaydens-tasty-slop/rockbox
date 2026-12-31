/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "landscape.h"
#include "motion.h"

#define TREE_HEIGHT (LCD_HEIGHT / 9)

static int hill_y(const struct hills *hills, int x)
{
    int place = x * 1000 / LCD_WIDTH;
    int height = sine(place * 6 / 10 + hills->phase) * 6 +
                 sine(place * 14 / 10 + 3 * hills->phase) * 3 +
                 sine(place * 31 / 10 + 5 * hills->phase);

    return hills->base - height * hills->rise / (10 * SINE_ONE);
}

int hills_top(const struct hills *hills)
{
    return hills->base - hills->rise - (hills->trees ? TREE_HEIGHT : 0);
}

/* Boughs that get wider downwards, in tiers that stand out a little */
static void draw_tree(int x, int bottom, int height, ui_color color)
{
    int half_width = height * 3 / 10, tier = MAX(height / 6, 1);

    ui_fill((struct rect){ x, bottom - height, 1, height }, color);
    for (int row = 0; row < height; row++) {
        int out = UI_SMALL ? 85 : 70 + row % tier * 30 / tier;
        int width = (half_width * row * out / 100 + height / 2) / height;
        ui_fill((struct rect){ x - width, bottom - height + row,
                               2 * width + 1, 1 }, color);
    }
}

static void draw_trees(const struct hills *hills)
{
    for (int i = 0; i < hills->trees; i++) {
        /* gathered in groups, no two alike */
        int spread = i * LCD_WIDTH / hills->trees;
        int x = spread + sine(i * 397 + hills->phase) * LCD_WIDTH / 9000;
        int height = TREE_HEIGHT * 6 / 10 +
                     sine(i * 733 + hills->phase) * TREE_HEIGHT * 4 / 10240;
        draw_tree(x, hill_y(hills, x) + 2, height, hills->tree_color);
    }
}

void hills_draw(const struct hills *hills)
{
    if (!ui_visible((struct rect){ 0, hills_top(hills), LCD_WIDTH,
                                   LCD_HEIGHT }))
        return;
    draw_trees(hills);
    for (int x = 0; x < LCD_WIDTH; x++) {
        int y = hill_y(hills, x);
        ui_fill((struct rect){ x, y, 1, LCD_HEIGHT - y }, hills->color);
    }
}
