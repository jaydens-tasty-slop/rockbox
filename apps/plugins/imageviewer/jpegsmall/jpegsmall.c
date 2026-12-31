/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Baseline JPEG files, with the loader for covers: it makes a reduced picture
 * straight from the file, and reads the file again for each size, so even large
 * photos fit in memory. */
#include "plugin.h"
#include "lib/pluginlib_bmp.h"
#include "../small_pictures.h"

#ifdef HAVE_JPEG
#define clip_jpeg_fd rb->clip_jpeg_fd
#endif

IMGDEC_HEADER

/* With this much to spare, the loader copies its inner loops there from the
 * slow flash. */
#ifdef HAVE_ALBUMART_CACHE
#define LOADER_CODE rb->jpeg_row_code_size()
#else
#define LOADER_CODE 0
#endif

static struct
{
    char path[MAX_PATH];
    int offset, size;                   /* size 0: up to the file's end */
    int width, height;
    int row, rows;                      /* how far the loader is */
    long next_report;
    int room[SMALL_PICTURE_SIZES];      /* to make each size in */
} jpeg;

/* ---- The loader ------------------------------------------------------------------- */

static bool must_stop(void)
{
    if (!iv->stop && !TIME_BEFORE(*rb->current_tick, jpeg.next_report))
    {
        jpeg.next_report = *rb->current_tick + HZ / 50;
        iv->cb_progress(jpeg.row, jpeg.rows);
    }
    return iv->stop;
}

static void take_row(uint32_t row, void *pixels, struct scaler_context *context)
{
    jpeg.row = row;
    format_native.output_row_8(row, pixels, context);
}

static void take_scaled_row(uint32_t row, void *pixels, struct scaler_context *context)
{
    jpeg.row = row;
    format_native.output_row_32[0](row, pixels, context);
}

static void take_scaled_yuv_row(uint32_t row, void *pixels, struct scaler_context *context)
{
    jpeg.row = row;
    format_native.output_row_32[1](row, pixels, context);
}

static unsigned int bitmap_size(struct bitmap *bitmap)
{
    return format_native.get_size(bitmap);
}

/* What the loader returns: below 0 is an error. */
static int run_loader(struct bitmap *bitmap, int memory, int format)
{
    static const struct custom_format rows = {
        .output_row_8 = take_row, .output_row_32 = { take_scaled_row, take_scaled_yuv_row },
        .get_size = bitmap_size, .must_stop = must_stop };
    int file = rb->open(jpeg.path, O_RDONLY);

    if (file < 0)
        return -1;
    rb->lseek(file, jpeg.offset, SEEK_SET);
    jpeg.row = 0;
    jpeg.rows = bitmap->height;
    jpeg.next_report = *rb->current_tick;   /* nothing clears a decoder's memory */
    int result = clip_jpeg_fd(file, 0, jpeg.size, bitmap, memory, format | FORMAT_NATIVE, &rows);
    rb->close(file);
    return result;
}

/* ---- For the viewer ------------------------------------------------------------------ */

static struct bitmap reduced_bitmap(int divisor, void *memory)
{
    return (struct bitmap){ .width = jpeg.width / divisor, .height = jpeg.height / divisor,
                            .data = memory };
}

static int room_for(int divisor)
{
    return jpeg.room[small_picture_index(divisor)];
}

/* Asks the loader what each size would take. It doesn't count what it loses to
 * alignment on the way. A size that leaves nothing of the picture takes
 * nothing; the viewer won't ask for it. */
static void find_rooms(void)
{
    void *memory = small_picture_room(0);

    for (int index = 0; index < SMALL_PICTURE_SIZES; index++)
    {
        struct bitmap bitmap = reduced_bitmap(1 << index, memory);

        if (!bitmap.width || !bitmap.height)
        {
            jpeg.room[index] = 0;
            continue;
        }
        int room = run_loader(&bitmap, small_pictures_memory(),
                              FORMAT_RESIZE | FORMAT_RETURN_SIZE);
        jpeg.room[index] = room > 0 ? room + (int)sizeof(long) : INT_MAX;
    }
}

static int load_image(char *filename, struct image_info *info, unsigned char *buffer,
                      ssize_t *buffer_size, int offset, int file_size)
{
    struct bitmap whole = { .width = 0 };

    rb->strlcpy(jpeg.path, filename, sizeof(jpeg.path));
    jpeg.offset = offset;
    jpeg.size = offset ? file_size : 0;
    small_pictures_start(buffer, *buffer_size);
    whole.data = small_picture_room(0);
    run_loader(&whole, small_pictures_memory(), FORMAT_RETURN_SIZE);
    if (whole.width <= 0 || whole.height <= 0)
        return PLUGIN_JPEG_PROGRESSIVE;     /* or damaged */
    info->x_size = jpeg.width = whole.width;
    info->y_size = jpeg.height = whole.height;
    find_rooms();
    *buffer_size = small_pictures_memory();
    return PLUGIN_OK;
}

static int get_image(struct image_info *info, int frame, int divisor)
{
    (void)frame;
    info->width = jpeg.width / divisor;
    info->height = jpeg.height / divisor;
    info->data = small_picture_find(divisor);
    if (info->data)
        return PLUGIN_OK;

    size_t needed = room_for(divisor);
    size_t room = MAX(needed, MIN(needed + LOADER_CODE, small_pictures_memory()));
    void *memory = small_picture_room(room);
    if (!memory)
        return PLUGIN_ERROR;
    struct bitmap bitmap = reduced_bitmap(divisor, memory);
    int result = run_loader(&bitmap, room, FORMAT_RESIZE | FORMAT_DITHER);
    if (iv->stop)
        return PLUGIN_ABORT;
    if (result <= 0)
        return PLUGIN_ERROR;
    small_picture_keep(divisor, info->width, info->height);
    info->data = memory;
    return PLUGIN_OK;
}

const struct image_decoder image_decoder = {
    .img_mem = room_for, .load_image = load_image, .get_image = get_image,
    .draw_image_rect = small_picture_draw };
