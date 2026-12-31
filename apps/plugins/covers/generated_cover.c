/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "generated_cover.h"
#include "between_frames.h"
#include "lib/ui/ui.h"

/* The letters are drawn once in the user's font and enlarged from there:
 * smoothly, and then with the edges made sharp again. */
#define SOFT_EDGE     64        /* of 256: how wide an enlarged edge is */

static const char *drawn_letters;
static int glyphs_width, glyphs_height;
/* the two rows of them in memory, that an enlarged one lies between */
static int glyph_row_numbers[2];

/* Top left and bottom right; white letters are readable on all of them */
static const ui_color color_pairs[][2] = {
    { 0xc2566e, 0x6a2350 }, { 0xd07a3c, 0x7c2f2a }, { 0xb08a2e, 0x5c4a1a },
    { 0x6d9a45, 0x24523a }, { 0x3a9d86, 0x155060 }, { 0x3f93b8, 0x1d3f74 },
    { 0x5b7bd0, 0x35307e }, { 0x8a68c8, 0x452a72 }, { 0xb45fae, 0x57265f },
    { 0x7c8798, 0x343c4c }, { 0xa4705c, 0x4a2d30 }, { 0x4c8f63, 0x1f4a50 },
};

static void measure_glyphs(const char *letters)
{
    drawn_letters = letters;
    glyphs_width = MIN(ui_text_width(letters), GLYPHS_WIDTH);
    glyphs_height = rb->font_get(FONT_UI)->height;
    glyph_row_numbers[0] = glyph_row_numbers[1] = -1;
}

static const fb_data *glyph_row(int y)
{
    fb_data *row = between_frames->cover.glyph_rows[y & 1];

    if (glyph_row_numbers[y & 1] != y) {
        glyph_row_numbers[y & 1] = y;
        ui_text_picture(row, glyphs_width, 1, drawn_letters, y);
    }
    return row;
}

static int glyph_at(int x, int y)
{
    if (x < 0 || y < 0 || x >= glyphs_width || y >= glyphs_height)
        return 0;
    return RGB_UNPACK_GREEN(FB_UNPACK_SCALAR_LCD(glyph_row(y)[x]));
}

/* How much of the letters covers a place between the glyphs' pixels, given in
 * 256ths of one: 0 to 256 */
static int letters_at(int x, int y)
{
    int column = x >> 8, row = y >> 8, right = x & 0xff, below = y & 0xff;
    int upper = glyph_at(column, row) * (256 - right) +
                glyph_at(column + 1, row) * right;
    int lower = glyph_at(column, row + 1) * (256 - right) +
                glyph_at(column + 1, row + 1) * right;
    int average = (upper * (256 - below) + lower * below) >> 16;

    return ui_clamp((average - 128) * 256 / SOFT_EDGE + 128, 0, 256);
}

/* ---- a note, in 256ths of the cover's side ---- */

static int inside(int distance)         /* 0 to 256, soft at the edge */
{
    return ui_clamp(distance * 64 + 128, 0, 256);
}

static int head_at(int x, int y, int middle_x, int middle_y)
{
    const int radius = 24;
    int from_middle = (x - middle_x) * (x - middle_x) +
                      (y - middle_y) * (y - middle_y);

    return inside((radius * radius - from_middle) / (2 * radius));
}

static int box_at(int x, int y, int left, int top, int right, int bottom)
{
    return inside(MIN(MIN(x - left, right - x), MIN(y - top, bottom - y)));
}

static int note_at(int x, int y)
{
    int slant = (x - 100) / 5;          /* the beam rises to the right */
    int heads = MAX(head_at(x, y, 88, 182), head_at(x, y, 166, 166));
    int stems = MAX(box_at(x, y, 100, 76, 112, 182),
                    box_at(x, y, 178, 60, 190, 166));

    return MAX(MAX(heads, stems),
               box_at(x, y + slant, 100, 72, 190, 98));
}

/* ---- */

struct design {
    int side;
    bool is_note;
    ui_color top, bottom;
    int scale;                  /* glyph pixels a pixel, in 256ths */
    int left, above;            /* the letters' corner */
};

static ui_color color_at(const struct design *design, int x, int y)
{
    int side = design->side;
    ui_color color = ui_mix(design->top, design->bottom,
                            (x + 2 * y) * 100 / (3 * side));
    int from_corner = (side - x) * (side - x) + (side - y) * (side - y);

    /* a quarter of a record in the corner */
    if (from_corner < side * side * 9 / 16 &&
        from_corner > side * side / 25)
        color = ui_mix(color, 0xffffff, 9);

    int letters = design->is_note ? note_at(x * 256 / side, y * 256 / side)
                  : letters_at((x - design->left) * design->scale,
                             (y - design->above) * design->scale);
    return letters ? ui_mix(color, 0xffffff, letters * 100 / 256) : color;
}

static struct design make_design(int side, const char *letters, uint32_t seed)
{
    const ui_color *pair = color_pairs[seed % ARRAYLEN(color_pairs)];
    struct design design = {
        .side = side, .top = pair[0], .bottom = pair[1],
        .is_note = letters[0] == '\0',
    };

    if (design.is_note)
        return design;
    measure_glyphs(letters);
    int height = MIN(side * 6 / 10,
                     side * 8 / 10 * glyphs_height / glyphs_width);
    int width = height * glyphs_width / glyphs_height;
    design.scale = glyphs_height * 256 / height;
    design.left = (side - width) / 2;
    design.above = (side - height) / 2;
    return design;
}

void generate_cover(struct block *blocks, int side, const char *letters,
                    uint32_t seed)
{
    rgb565 *rows = between_frames->cover.rows;
    struct design design = make_design(side, letters, seed);

    for (int i = 0; i < side * side; i++) {
        ui_color color = color_at(&design, i % side, i / side);
        int place = i % (BLOCK_SIDE * side);

        rows[place] = rgb565_pack(color >> 16, color >> 8 & 0xff,
                                  color & 0xff);
        if (place == BLOCK_SIDE * side - 1) {
            blocks_encode(blocks, rows, side);
            blocks += side / BLOCK_SIDE;
        }
    }
}
