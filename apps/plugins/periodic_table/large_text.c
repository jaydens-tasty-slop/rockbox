/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "large_text.h"

/* How much of a font's pixel is ink, 0..15; none outside the letter */
static int ink_at(const struct font *font, const unsigned char *bits,
                  int width, int x, int y)
{
    if (x < 0 || y < 0 || x >= width || y >= (int)font->height)
        return 0;
    if (font->depth) {
        int pixel = y * width + x;
        return 15 - (bits[pixel / 2] >> (pixel % 2 * 4) & 15);
    }
    return bits[y / 8 * width + x] >> (y % 8) & 1 ? 15 : 0;
}

/* The ink between four pixels, x and y in 1/256 pixel; 0..255. Steeper than
 * a plain mix, or the enlarged edge would be a blur. */
static int smooth_ink_at(const struct font *font, const unsigned char *bits,
                         int width, int x, int y)
{
    int column = x >> 8, row = y >> 8;
    int right = x & 255, down = y & 255;
    int upper = ink_at(font, bits, width, column, row) * (256 - right) +
                ink_at(font, bits, width, column + 1, row) * right;
    int lower = ink_at(font, bits, width, column, row + 1) * (256 - right) +
                ink_at(font, bits, width, column + 1, row + 1) * right;
    int ink = (upper * (256 - down) + lower * down) / (15 * 257);

    return ui_clamp((ink - 128) * 5 / 2 + 128, 0, 255);
}

void draw_large_text(struct rect r, const char *text, ui_color color)
{
    struct font *font = rb->font_get(FONT_UI);
    int step = font->height * 256 / r.h;        /* 1/256 font px a pixel */
    int x = rect_mid_x(r) - ui_text_width(text) * 128 / step;

    if (!ui_visible(r))
        return;
    for (; *text; text++) {
        const unsigned char *bits = rb->font_get_bits(font, *text);
        int width = rb->font_get_width(font, *text);
        int large_width = width * 256 / step;

        for (int i = 0; i < large_width * r.h; i++) {
            int column = i % large_width, row = i / large_width;
            int ink = smooth_ink_at(font, bits, width,
                                    column * step + step / 2 - 128,
                                    row * step + step / 2 - 128);
            if (ink > 0)
                ui_fill_alpha((struct rect){ x + column, r.y + row, 1, 1 },
                              color, ink);
        }
        x += large_width;
    }
}
