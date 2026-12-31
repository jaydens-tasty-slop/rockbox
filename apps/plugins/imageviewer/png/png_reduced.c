/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The png decoder of the modern image viewer. It reads the file again for each
 * size and makes the reduced picture row by row, so neither the file nor the
 * whole picture has to fit in memory. A file that ends too soon shows what
 * there is of it, in steps of 32 KB unpacked: inflate() hands out no less. */
#include "plugin.h"
#include "lib/small_inflate.h"
#include "../dithered.h"
#include "../small_pictures.h"
#include "png_rows.h"

/* More would take minutes. */
#define MAX_PIXELS      100000000

struct sums { uint32_t red, green, blue; };

static struct png_file png;
static struct png_rows rows;
static char path[MAX_PATH];

static struct inflate_memory *inflate_memory;
static void *row_memory;

/* The picture being made. */
static struct
{
    fb_data *pixels;
    struct sums *sums;                  /* one for each pixel of a row */
    int width, height;
    int divisor, shift;
} target;

/* ---- Memory ------------------------------------------------------------------------- */

static int memory_for(int divisor)
{
    int64_t width = png.width / divisor, height = png.height / divisor;
    int64_t size = width * height * FB_DATA_SZ + width * sizeof(struct sums) + 4;
    return MIN(size, INT_MAX);
}

static bool share_out_memory(unsigned char *buffer, size_t size)
{
    uint64_t taken = sizeof(*inflate_memory) + png_rows_memory(&png) + 4;

    if (taken >= size)
        return false;
    inflate_memory = (struct inflate_memory *)ALIGN_UP((uintptr_t)buffer, 4);
    row_memory = inflate_memory + 1;
    small_pictures_start(buffer + taken, size - taken);
    return true;
}

static bool prepare_target(int divisor)
{
    size_t pixels_size = ALIGN_UP((size_t)target.width * target.height * FB_DATA_SZ, 4);
    unsigned char *room = small_picture_room(memory_for(divisor));

    if (!room)
        return false;
    target.pixels = (fb_data *)room;
    target.sums = (struct sums *)(room + pixels_size);
    rb->memset(target.pixels, 0, pixels_size);
    rb->memset(target.sums, 0, target.width * sizeof(struct sums));
    return true;
}

/* ---- Making a picture ------------------------------------------------------------------ */

/* Clear parts are white, as on the page that most drawings are made for. */
static void add_pixel(struct sums *sums, struct png_color color)
{
    if (color.alpha == 255)
    {
        sums->red += color.red;
        sums->green += color.green;
        sums->blue += color.blue;
        return;
    }
    sums->red += 255 - (255 - color.red) * color.alpha / 255;
    sums->green += 255 - (255 - color.green) * color.alpha / 255;
    sums->blue += 255 - (255 - color.blue) * color.alpha / 255;
}

static void finish_target_row(int y)
{
    fb_data *to = target.pixels + y * target.width;

    for (int x = 0; x < target.width; x++)
    {
        const struct sums *sums = &target.sums[x];
        to[x] = dithered_pixel(sums->red >> target.shift, sums->green >> target.shift,
                               sums->blue >> target.shift, x, y);
    }
    rb->memset(target.sums, 0, target.width * sizeof(struct sums));
}

/* Each pixel is the average of the square of pixels that it stands for. */
static bool take_row(struct png_rows *from, const struct png_row_place *place)
{
    int divisor = target.divisor, index = 0;

    if (place->y % 8 == 0)
        iv->cb_progress(place->y, png.height);
    for (int x = 0; x < target.width; x++)
        for (int i = 0; i < divisor; i++)
            add_pixel(&target.sums[x], png_row_pixel(from, index++));
    if ((place->y + 1) % divisor == 0)
        finish_target_row(place->y / divisor);
    return !iv->stop && place->y + 1 < target.height * divisor;
}

/* An interlaced picture doesn't come in order, so one pixel stands for its
 * square. A small picture is complete after the first passes. */
static bool take_interlaced_row(struct png_rows *from, const struct png_row_place *place)
{
    int divisor = target.divisor, y = place->y / divisor;

    if (from->finished % 8 == 0)
        iv->cb_progress(from->finished, png.height * 2);
    if (iv->stop || (divisor >= 8 && from->pass > 0))
        return false;
    if (place->y % divisor || y >= target.height)
        return true;
    for (int i = 0; i < place->count; i++)
    {
        int x = place->x + i * place->x_step;
        struct sums sums = { 0, 0, 0 };

        if (x % divisor || x / divisor >= target.width)
            continue;
        add_pixel(&sums, png_row_pixel(from, i));
        target.pixels[y * target.width + x / divisor] =
            dithered_pixel(sums.red, sums.green, sums.blue, x / divisor, y);
    }
    return true;
}

static bool make_picture(void)
{
    if (!png_start_data(&png, path))
        return false;
    rows.take_row = png.interlaced ? take_interlaced_row : take_row;
    png_rows_start(&rows, &png, row_memory);
    /* Its result doesn't matter: what counts is the rows that came out. */
    inflate((struct inflate *)inflate_memory, INFLATE_ZLIB, png_read_data, &png,
            png_rows_write, &rows);
    png_file_close(&png);
    return rows.finished > 0;
}

/* ---- For the viewer ---------------------------------------------------------------------- */

static int load_image(char *filename, struct image_info *info, unsigned char *buffer,
                      ssize_t *buffer_size, int offset, int file_size)
{
    rb->strlcpy(path, filename, sizeof(path));
    if (!png_file_open(&png, path, offset, offset ? file_size : 0))
        return PLUGIN_ERROR;
    if ((int64_t)png.width * png.height > MAX_PIXELS)
        return PLUGIN_TOO_LARGE;
    if (!share_out_memory(buffer, *buffer_size))
        return PLUGIN_OUTOFMEM;
    info->x_size = png.width;
    info->y_size = png.height;
    *buffer_size = small_pictures_memory();
    return PLUGIN_OK;
}

static int get_image(struct image_info *info, int frame, int divisor)
{
    (void)frame;
    info->width = target.width = png.width / divisor;
    info->height = target.height = png.height / divisor;
    info->data = small_picture_find(divisor);
    if (info->data)
        return PLUGIN_OK;
    target.divisor = divisor;
    target.shift = 2 * small_picture_index(divisor);
    if (!prepare_target(divisor) || !make_picture())
        return PLUGIN_ERROR;
    if (iv->stop)
        return PLUGIN_ABORT;
    small_picture_keep(divisor, target.width, target.height);
    info->data = target.pixels;
    return PLUGIN_OK;
}

const struct image_decoder image_decoder = {
    .img_mem = memory_for, .load_image = load_image, .get_image = get_image,
    .draw_image_rect = small_picture_draw };

IMGDEC_HEADER
