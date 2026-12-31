/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "qr_read.h"

#define BLOCK_PIXELS (QR_BLOCK * QR_BLOCK)
/* A block with less between its darkest and its lightest pixel is all of one
 * colour: noise is no pattern */
#define FLAT 24
#define MOST_CORNERS 6
#define SHARPENING 4

const struct qr_look qr_looks[QR_LOOKS] = {
    { .light_on_dark = false, .sharpen = true },
    { .light_on_dark = true, .sharpen = true },
    { .light_on_dark = false, .sharpen = false },
    { .light_on_dark = true, .sharpen = false },
};

/* Moves each pixel away from the mean of its eight neighbours, of which the
 * near ones count twice; the picture's edge stays */
static void sharpen(uint8_t rows[2][QR_MOST_SIDE], uint8_t *picture,
                    int width, int height)
{
    /* as they were: the row above, and this one */
    uint8_t *above = rows[0], *here = rows[1];

    memcpy(above, picture, width);
    for (int y = 1; y < height - 1; y++) {
        uint8_t *row = picture + y * width, *swap = above;
        const uint8_t *below = row + width;

        memcpy(here, row, width);
        for (int x = 1; x < width - 1; x++) {
            int around = above[x - 1] + 2 * above[x] + above[x + 1] +
                         2 * here[x - 1] + 2 * here[x + 1] +
                         below[x - 1] + 2 * below[x] + below[x + 1];
            int value = here[x] + (12 * here[x] - around) * SHARPENING / 12;
            row[x] = MAX(0, MIN(255, value));
        }
        above = here;
        here = swap;
    }
}

/* What lies halfway between black and white in this block, if it has both */
static int block_threshold(const uint8_t *pixels, int width,
                           const uint8_t *left, const uint8_t *above)
{
    int sum = 0, darkest = 255, lightest = 0, around;

    for (int y = 0; y < QR_BLOCK; y++, pixels += width)
        for (int x = 0; x < QR_BLOCK; x++) {
            sum += pixels[x];
            darkest = MIN(darkest, pixels[x]);
            lightest = MAX(lightest, pixels[x]);
        }
    if (lightest - darkest > FLAT)
        return sum / BLOCK_PIXELS;
    /* One colour: black if the blocks before it say so, else the paper */
    if (!left || !above)
        return darkest / 2;
    around = (2 * *left + *above + above[-1]) / 4;
    return darkest < around ? around : darkest / 2;
}

/* A threshold for each block and its surroundings, for the light seldom
 * falls evenly */
static void make_black_and_white(uint8_t *thresholds, uint8_t *picture,
                                 int width, int height)
{
    int columns = (width + QR_BLOCK - 1) / QR_BLOCK;
    int rows = (height + QR_BLOCK - 1) / QR_BLOCK;

    for (int row = 0; row < rows; row++)
        for (int column = 0; column < columns; column++) {
            uint8_t *at = thresholds + row * columns + column;
            /* the last ones overlap those before */
            int x = MIN(column * QR_BLOCK, width - QR_BLOCK);
            int y = MIN(row * QR_BLOCK, height - QR_BLOCK);
            *at = block_threshold(picture + y * width + x, width,
                                  column ? at - 1 : NULL,
                                  row && column ? at - columns : NULL);
        }
    for (int row = 0; row < rows; row++)
        for (int column = 0; column < columns; column++) {
            int middle_x = MAX(2, MIN(columns - 3, column));
            int middle_y = MAX(2, MIN(rows - 3, row));
            int sum = 0;

            for (int i = 0; i < 25; i++)
                sum += thresholds[(middle_y + i / 5 - 2) * columns +
                                  middle_x + i % 5 - 2];
            for (int y = row * QR_BLOCK;
                    y < MIN(height, (row + 1) * QR_BLOCK); y++)
                for (int x = column * QR_BLOCK;
                        x < MIN(width, (column + 1) * QR_BLOCK); x++) {
                    uint8_t *pixel = &picture[y * width + x];
                    *pixel = *pixel * 25 <= sum ? QUIRC_PIXEL_BLACK :
                                                  QUIRC_PIXEL_WHITE;
                }
        }
}

static int side_of(const struct qr_corners *corners)
{
    int x = abs(corners->top_right.x - corners->top_left.x);
    int y = abs(corners->top_right.y - corners->top_left.y);

    /* from middle to middle, and half a capstone at each end */
    return (MAX(x, y) + 7 * corners->cell) / QUIRC_PART;
}

const char *qr_read(struct qr_work *work, uint8_t *picture,
                    int width, int height, const struct qr_look *look,
                    bool (*wanted)(const char *text), bool (*go_on)(void),
                    bool *any)
{
    struct qr_corners corners[MOST_CORNERS];
    struct quirc *finder = &work->finder;
    int count;

    *any = false;
    work->side = 0;
    if (width < QR_LEAST_SIDE || height < QR_LEAST_SIDE ||
            width > QR_MOST_SIDE || height > QR_MOST_SIDE ||
            (width / QR_BLOCK + 1) * (height / QR_BLOCK + 1) > QR_MOST_BLOCKS)
        return NULL;
    if (look->light_on_dark)
        for (int i = 0; i < width * height; i++)
            picture[i] = 255 - picture[i];
    if (look->sharpen)
        sharpen(work->rows, picture, width, height);
    make_black_and_white(work->thresholds, picture, width, height);
    if (!go_on())
        return NULL;

    finder->pixels = picture;
    finder->w = width;
    finder->h = height;
    quirc_find_capstones(finder);
    count = qr_find_corners(finder, corners, MOST_CORNERS);
    if (count)
        work->side = side_of(&corners[0]);
    for (int attempt = 0; attempt < QR_MOST_ATTEMPTS; attempt++)
        for (int i = 0; i < count; i++) {
            const char *text = (const char *)work->data.payload;

            if (!go_on())
                return NULL;
            if (!qr_read_cells(finder, &corners[i], attempt, &work->code) ||
                    quirc_decode(&work->code, &work->data) != QUIRC_SUCCESS)
                continue;
            *any = true;
            if (wanted(text))
                return text;
        }
    return NULL;
}
