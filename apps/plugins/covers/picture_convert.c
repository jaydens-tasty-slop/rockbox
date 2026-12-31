/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rockbox's decoders give the picture row by row, scaled to the size asked
 * for, to the functions in a struct custom_format. */
#include "picture_convert.h"
#include "picture_file.h"
#include "lib/feature_wrappers.h"
#include "../../recorder/jpeg_common.h"

/* The picture is measured in a box of this size */
#define MEASURE_SIDE 1024
/* Something above 0: the decoders return it for success */
#define SUCCESS      4

#define DECODE_FLAGS (FORMAT_NATIVE | FORMAT_RESIZE)

static int file = -1;
static bool (*may_go_on)(void);
static bool stopped;

static int enlarge;                     /* 2: the rows come at half size */
static int skip_left, skip_above;       /* of the decoder's pixels */

/* ---- rows from the decoder ---- */

/* Asked by the JPEG decoder for every block, and after each row. The BMP
 * decoder can't be stopped: at the end of the file it has nothing left to read,
 * and is done at once. */
static bool must_stop(void)
{
    static long last_asked;

    if (!stopped && *rb->current_tick != last_asked) {
        last_asked = *rb->current_tick;
        stopped = !may_go_on();
        if (stopped)
            rb->lseek(file, 0, SEEK_END);
    }
    return stopped;
}

static void take_row(int y, const rgb565 *pixels)
{
    int from = (y - skip_above) * enlarge;

    if (from >= 0 && from < LARGE_SIDE)
        for (int i = 0; i < enlarge; i++)
            picture_file_row(from + i, pixels);
    must_stop();
}

static rgb565 line[LARGE_SIDE];

static void put_pixel(int x, int red, int green, int blue)
{
    rgb565 pixel = rgb565_pack(red, green, blue);

    for (int i = 0; i < enlarge; i++)
        line[x * enlarge + i] = pixel;
}

static void row_as_it_is(uint32_t y, void *row, struct scaler_context *context)
{
    const struct uint8_rgb *pixel = (struct uint8_rgb *)row + skip_left;

    (void)context;
    for (int x = 0; x < LARGE_SIDE / enlarge; x++, pixel++)
        put_pixel(x, pixel->red, pixel->green, pixel->blue);
    take_row(y, line);
}

static void row_scaled(uint32_t y, void *row, struct scaler_context *context)
{
    const struct uint32_argb *pixel = (struct uint32_argb *)row + skip_left;

    (void)context;
    for (int x = 0; x < LARGE_SIDE / enlarge; x++, pixel++)
        put_pixel(x, SC_OUT(pixel->r, context), SC_OUT(pixel->g, context),
                  SC_OUT(pixel->b, context));
    take_row(y, line);
}

static void row_scaled_yuv(uint32_t y, void *row,
                           struct scaler_context *context)
{
    const struct uint32_argb *pixel = (struct uint32_argb *)row + skip_left;
    unsigned red, green, blue;

    (void)context;
    for (int x = 0; x < LARGE_SIDE / enlarge; x++, pixel++) {
        yuv_to_rgb(SC_OUT(pixel->b, context), SC_OUT(pixel->g, context),
                   SC_OUT(pixel->r, context), &red, &green, &blue);
        put_pixel(x, red, green, blue);
    }
    take_row(y, line);
}

static unsigned int no_bitmap(struct bitmap *bitmap)
{
    (void)bitmap;
    return SUCCESS;
}

static const struct custom_format to_rows = {
    .output_row_8 = row_as_it_is,
    .output_row_32 = { row_scaled, row_scaled_yuv },
    .get_size = no_bitmap,
    .must_stop = must_stop,
};

/* ---- decoding ---- */

static int decode(const struct picture_source *source, struct bitmap *bitmap,
                  size_t work_size, int flags)
{
    if (rb->lseek(file, source->offset, SEEK_SET) < 0)
        return -1;
    if (source->kind == PICTURE_BMP)
        return scaled_read_bmp_fd(file, bitmap, work_size, flags, &to_rows);
    return clip_jpeg_fd(file, source->flags, source->size, bitmap, work_size,
                        flags, &to_rows);
}

/* The size at which the picture's short side is `side` pixels */
static void fill_square(struct bitmap *bitmap, int side)
{
    int width = MAX(bitmap->width, 1), height = MAX(bitmap->height, 1);

    if (width >= height) {
        bitmap->width = MIN(side * width / height, 2 * side);
        bitmap->height = side;
    } else {
        bitmap->width = side;
        bitmap->height = MIN(side * height / width, 2 * side);
    }
}

/* Of a booklet's cover opened flat, the right half is the front */
static int cut_at_left(const struct bitmap *bitmap, int side)
{
    bool is_spread = bitmap->width > side * 17 / 10;

    return is_spread ? bitmap->width - side : (bitmap->width - side) / 2;
}

/* false: it needs more memory than there is */
static bool choose_size(const struct picture_source *source,
                        const struct bitmap *measured, struct bitmap *bitmap,
                        size_t work_size)
{
    int side = LARGE_SIDE / enlarge;

    *bitmap = *measured;
    fill_square(bitmap, side);
    int needed = decode(source, bitmap, work_size,
                        DECODE_FLAGS | FORMAT_RETURN_SIZE);
    if (needed <= 0 || needed > (int)work_size)
        return false;
    skip_left = cut_at_left(bitmap, side);
    skip_above = (bitmap->height - side) / 2;
    return true;
}

static bool convert(const struct picture_source *source, void *work,
                    size_t work_size)
{
    struct bitmap measured = {
        .width = MEASURE_SIDE, .height = MEASURE_SIDE, .data = work,
    }, bitmap;

    if (decode(source, &measured, work_size, DECODE_FLAGS |
               FORMAT_KEEP_ASPECT | FORMAT_RETURN_SIZE) <= 0)
        return false;
    enlarge = 1;
    if (!choose_size(source, &measured, &bitmap, work_size)) {
        enlarge = 2;
        if (!choose_size(source, &measured, &bitmap, work_size))
            return false;
    }
    return decode(source, &bitmap, work_size, DECODE_FLAGS) > 0;
}

enum convert_result picture_convert(const struct picture_source *source,
                                    void *work, size_t work_size,
                                    bool (*keep_going)(void))
{
    bool converted;

    may_go_on = keep_going;
    stopped = false;
    file = rb->open(source->path, O_RDONLY);
    if (file < 0)
        return CONVERT_STOPPED;         /* too many open files: later */
    converted = convert(source, work, work_size);
    rb->close(file);
    return stopped ? CONVERT_STOPPED
         : converted ? CONVERT_DONE : CONVERT_BAD_PICTURE;
}
