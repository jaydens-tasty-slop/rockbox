/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rockbox's decoders give the picture row by row, scaled to the size asked
 * for, to the functions in a struct custom_format. */
#include "picture_grey.h"
#include "lib/feature_wrappers.h"

/* A file that says it has more parts before its picture is refused */
#define MOST_JPEG_PARTS 200
#define MOST_SIDE 32767

static int file = -1;
static uint8_t *to;
static int row_width, row_count;
static bool (*may_go_on)(void);
static bool stopped;

/* ---- the file's first bytes ---- */

/* Finds the part with the size, past all others, such as a small picture of
 * the same thing */
static void look_at_jpeg(int from, struct picture *picture)
{
    uint8_t part[9];

    picture->kind = PICTURE_UNREADABLE;
    for (int i = 0; i < MOST_JPEG_PARTS; i++) {
        if (rb->lseek(from, i ? 0 : 2, i ? SEEK_CUR : SEEK_SET) < 0 ||
                rb->read(from, part, sizeof(part)) != sizeof(part) ||
                part[0] != 0xff)
            return;
        int kind = part[1], length = part[2] << 8 | part[3];
        if (kind >= 0xc0 && kind <= 0xcf && kind != 0xc4 && kind != 0xc8 &&
                kind != 0xcc) {
            picture->height = part[5] << 8 | part[6];
            picture->width = part[7] << 8 | part[8];
            picture->kind = kind <= 0xc1 ? PICTURE_JPEG
                          : kind == 0xc2 ? PICTURE_COARSE_JPEG
                                         : PICTURE_UNKNOWN;
            return;
        }
        if (length < 2 || rb->lseek(from, length + 2 - (int)sizeof(part),
                                    SEEK_CUR) < 0)
            return;
    }
}

static int32_t number_at(const uint8_t *bytes)
{
    return (int32_t)(bytes[0] | bytes[1] << 8 | bytes[2] << 16 |
                     (uint32_t)bytes[3] << 24);
}

void picture_look_at(const char *path, struct picture *picture)
{
    static const uint8_t png[] = { 0x89, 'P', 'N', 'G' };
    uint8_t start[26];
    int from = rb->open(path, O_RDONLY);

    *picture = (struct picture) { .kind = PICTURE_UNREADABLE };
    if (from < 0)
        return;
    if (rb->read(from, start, sizeof(start)) == sizeof(start)) {
        picture->kind = PICTURE_UNKNOWN;
        if (start[0] == 0xff && start[1] == 0xd8)
            look_at_jpeg(from, picture);
        else if (!rb->memcmp(start, png, sizeof(png)))
            picture->kind = PICTURE_PNG;
        else if (start[0] == 'B' && start[1] == 'M') {
            int32_t height = number_at(start + 22);

            picture->kind = PICTURE_BMP;
            picture->width = number_at(start + 18);
            /* below 0: the rows come from the top */
            picture->height = height < 0 && height > -MOST_SIDE ? -height
                                                                : height;
        }
    }
    rb->close(from);
    if (picture->kind >= PICTURE_JPEG &&
            (picture->width <= 0 || picture->width > MOST_SIDE ||
             picture->height <= 0 || picture->height > MOST_SIDE))
        picture->kind = PICTURE_UNREADABLE;
}

/* ---- rows from the decoder ---- */

/* The decoders can't be stopped. At the end of the file they have nothing
 * left to read, and are done at once. */
static bool is_wanted(uint32_t y)
{
    if (!stopped && !may_go_on()) {
        stopped = true;
        rb->lseek(file, 0, SEEK_END);
    }
    return !stopped && y < (uint32_t)row_count;
}

#ifdef HAVE_LCD_COLOR
static uint8_t grey_of(unsigned red, unsigned green, unsigned blue)
{
    return (red * 5 + green * 9 + blue * 2) / 16;
}

static void row_as_it_is(uint32_t y, void *row, struct scaler_context *context)
{
    const struct uint8_rgb *pixel = row;

    (void)context;
    for (int x = 0; is_wanted(y) && x < row_width; x++, pixel++)
        to[y * row_width + x] = grey_of(pixel->red, pixel->green, pixel->blue);
}

static void row_scaled(uint32_t y, void *row, struct scaler_context *context)
{
    const struct uint32_argb *pixel = row;

    for (int x = 0; is_wanted(y) && x < row_width; x++, pixel++)
        to[y * row_width + x] = grey_of(SC_OUT(pixel->r, context),
                                        SC_OUT(pixel->g, context),
                                        SC_OUT(pixel->b, context));
}

/* A JPEG's own colours: the brightness is where blue would be */
static void row_scaled_yuv(uint32_t y, void *row,
                           struct scaler_context *context)
{
    const struct uint32_argb *pixel = row;

    for (int x = 0; is_wanted(y) && x < row_width; x++, pixel++)
        to[y * row_width + x] = MIN(SC_OUT(pixel->b, context), 255);
}
#else
static void row_as_it_is(uint32_t y, void *row, struct scaler_context *context)
{
    (void)context;
    if (is_wanted(y))
        rb->memcpy(to + y * row_width, row, row_width);
}

static void row_scaled(uint32_t y, void *row, struct scaler_context *context)
{
    const uint32_t *pixel = row;

    for (int x = 0; is_wanted(y) && x < row_width; x++, pixel++)
        to[y * row_width + x] = SC_OUT(*pixel, context);
}
#endif

static unsigned int no_bitmap(struct bitmap *bitmap)
{
    (void)bitmap;
    return 4;                           /* above 0: the decoders return it for
                                         * success */
}

static const struct custom_format to_grey = {
    .output_row_8 = row_as_it_is,
#ifdef HAVE_LCD_COLOR
    .output_row_32 = { row_scaled, row_scaled_yuv },
#else
    .output_row_32 = row_scaled,
#endif
    .get_size = no_bitmap,
};

/* Both sides by the same part, in 1024ths */
static void shrink(struct picture *picture, int most, int most_side)
{
    int width = picture->width, height = picture->height, part = 1024;

    while (part > 1 && (width * part / 1024 > most_side ||
                        height * part / 1024 > most_side ||
                        (width * part / 1024) * (height * part / 1024) > most))
        part--;
    picture->width = MAX(width * part / 1024, 1);
    picture->height = MAX(height * part / 1024, 1);
}

bool picture_read_grey(const char *path, struct picture *picture,
                       uint8_t *grey, int most, int most_side,
                       void *work, size_t work_size, bool (*go_on)(void))
{
    struct bitmap bitmap = { .data = work };
    int flags = FORMAT_NATIVE | FORMAT_RESIZE, result = -1;

    shrink(picture, most, most_side);
    bitmap.width = row_width = picture->width;
    bitmap.height = row_count = picture->height;
    to = grey;
    may_go_on = go_on;
    stopped = false;
    file = rb->open(path, O_RDONLY);
    if (file < 0)
        return false;
    if (picture->kind == PICTURE_BMP)
        result = scaled_read_bmp_fd(file, &bitmap, work_size, flags, &to_grey);
#ifdef HAVE_JPEG
    else
        result = read_jpeg_fd(file, &bitmap, work_size, flags, &to_grey);
#endif
    rb->close(file);
    return result > 0 && !stopped && bitmap.width == row_width &&
           bitmap.height == row_count;
}
