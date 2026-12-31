/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Text in any loaded font, drawn here rather than by the core: for pages
 * that mix fonts and styles in a line. */
#include "ui_internal.h"

#define FULL_INK 15

/* One character's picture. Fonts are 1 bit a pixel, in bands of 8 rows with
 * a byte for each column, or 4 bits a pixel in rows. */
struct glyph {
    const unsigned char *bits;
    int width, height;
    bool smooth;                /* 4 bits */
};

/* How much ink a pixel has, 0..FULL_INK; none outside the picture */
static int glyph_ink(const struct glyph *glyph, int x, int y)
{
    int index = y * glyph->width + x;

    if (x < 0 || x >= glyph->width)
        return 0;
    if (!glyph->smooth)
        return (glyph->bits[y / 8 * glyph->width + x] >> (y % 8)) & 1
               ? FULL_INK : 0;

    /* the first of two pixels is the low half; 0 is full ink */
    int half = index & 1 ? glyph->bits[index / 2] >> 4
                         : glyph->bits[index / 2] & 0xf;
    return FULL_INK - half;
}

/* `lean`: how far the row is shifted to the right, 1/16 px. The ink of a
 * pixel is then shared by two. */
static void draw_glyph_row(const struct glyph *glyph, int x, int y, int row,
                           int lean, ui_color color)
{
    int whole = lean / 16, part = lean % 16;

    for (int column = 0; column <= glyph->width; column++) {
        int ink = glyph_ink(glyph, column, row) * (16 - part) +
                  glyph_ink(glyph, column - 1, row) * part;
        ui_blend_pixel(x + column + whole, y + row, color,
                       ink * 255 / (16 * FULL_INK));
    }
}

static void draw_slanted(const struct glyph *glyph, int x, int y, int ascent,
                         ui_color color)
{
    struct rect clip = ui_clip_get();
    int first = MAX(clip.y - y, 0);
    int last = MIN(rect_bottom(clip) - y, glyph->height);

    for (int row = first; row < last; row++) {
        /* about 12 degrees, from the line the letters stand on */
        int lean = MAX((ascent - row) * 27 / 8, 0);
        draw_glyph_row(glyph, x, y, row, lean, color);
    }
}

/* Quicker, as nothing leans: most text */
static void draw_upright(const struct glyph *glyph, int x, int y,
                         ui_color color)
{
    struct rect box = { x, y, glyph->width, glyph->height };
    struct rect seen = rect_intersection(box, ui_clip_get());

    for (int row = seen.y; row < rect_bottom(seen); row++)
        for (int column = seen.x; column < rect_right(seen); column++) {
            int ink = glyph_ink(glyph, column - x, row - y);
            if (ink)
                ui_blend_pixel(column, row, color, ink * 255 / FULL_INK);
        }
}

/* The width of the letter that marks from `c` on stand over, in
 * right-to-left text: there they come before it */
static int marked_letter_width(struct font *face, const ucschar_t *c)
{
    bool rtl;

    while (*c && rb->is_diacritic(*c, &rtl))
        c++;
    return *c ? rb->font_get_width(face, *c) : 0;
}

static struct glyph find_glyph(struct font *face, ucschar_t c)
{
    return (struct glyph){
        .bits = rb->font_get_bits(face, c),
        .width = rb->font_get_width(face, c), .height = face->height,
        .smooth = face->depth != 0,
    };
}

/* Left to right on the screen: text of the other direction is turned round,
 * and Arabic letters are joined */
void ui_text_run(int x, int y, const char *text, int font, bool slanted,
                 ui_color color)
{
    struct font *face = rb->font_get(font);
    struct rect clip = ui_clip_get();
    int lean = slanted ? face->height / 4 : 0;  /* at most, to the right */
    int last_width = 0;                 /* of the letter before x */

    if (UI_SPEECH && ui_speech_reads()) {
        int width, height;
        rb->font_getstringsize(text, &width, &height, font);
        ui_speech_text((struct rect){ x, y, width, height }, text);
        return;
    }
    for (const ucschar_t *c = rb->bidi_l2v((const unsigned char *)text, 1);
         *c && x < rect_right(clip); c++) {
        bool rtl, is_mark = rb->is_diacritic(*c, &rtl);
        int width = rb->font_get_width(face, *c), left = x;

        if (is_mark && rtl)
            left += (marked_letter_width(face, c) - width) / 2;
        else if (is_mark)
            left -= (last_width + width) / 2;
        if (left + width + lean > clip.x) {
            struct glyph glyph = find_glyph(face, *c);
            if (slanted)
                draw_slanted(&glyph, left, y, face->ascent, color);
            else
                draw_upright(&glyph, left, y, color);
        }
        if (!is_mark) {
            x += width;
            last_width = width;
        }
    }
}

/* The ink from `from` to `to` in one row, both in 1/100 px, on average */
static int ink_between(const struct glyph *glyph, int from, int to, int row)
{
    int ink = 0;

    for (int column = from / 100; column * 100 < to; column++) {
        int left = MAX(from, column * 100), right = MIN(to, column * 100 + 100);
        ink += glyph_ink(glyph, column, row) * (right - left);
    }
    return ink / (to - from);
}

/* `percent` as wide. `left` is in 1/100 px, so that the letters keep their
 * distances. */
static void draw_narrow(const struct glyph *glyph, int left, int y,
                        int percent, ui_color color)
{
    int first = left / 100, last = (left + glyph->width * percent) / 100;
    struct rect box = { first, y, last - first + 1, glyph->height };
    struct rect seen = rect_intersection(box, ui_clip_get());

    for (int row = seen.y; row < rect_bottom(seen); row++)
        for (int column = seen.x; column < rect_right(seen); column++) {
            int from = (column * 100 - left) * 100 / percent;
            int ink = ink_between(glyph, MAX(from, 0),
                                  from + 100 * 100 / percent, row - y);
            if (ink)
                ui_blend_pixel(column, row, color, ink * 255 / FULL_INK);
        }
}

void ui_text_line_narrow(int x, int y, const char *text, int percent,
                         ui_color color)
{
    struct font *face = rb->font_get(FONT_UI);
    int left = x * 100;

    for (const ucschar_t *c = rb->bidi_l2v((const unsigned char *)text, 1);
         *c; c++) {
        struct glyph glyph = find_glyph(face, *c);
        draw_narrow(&glyph, left, y, percent, color);
        left += glyph.width * percent;
    }
}
