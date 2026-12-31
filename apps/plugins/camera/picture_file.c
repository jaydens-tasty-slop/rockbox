/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "picture_file.h"
#include "avi_format.h"
#include "exif.h"
#include "lib/feature_wrappers.h"
#include "lib/pluginlib_bmp.h"
#include "jpeg_load.h"

/* So many chunks of a video may come before its first picture */
#define CHUNKS_TO_TRY 64

static bool find_first_frame(int file, uint32_t *place, uint32_t *size)
{
    uint8_t header[AVI_CHUNK_HEADER];

    *place = AVI_HEADER_SIZE;
    for (int i = 0; i < CHUNKS_TO_TRY; i++) {
        if (rb->lseek(file, *place, SEEK_SET) != (off_t)*place ||
            rb->read(file, header, sizeof(header)) != sizeof(header))
            return false;
        *size = avi_read_word(header + 4);
        if (*size > AVI_MOST_PICTURE)
            return false;
        if (avi_read_word(header) == AVI_PICTURE && *size) {
            *place += AVI_CHUNK_HEADER;
            return true;
        }
        *place += avi_chunk_bytes(*size);
    }
    return false;
}

/* Where the JPEG is in the file. size 0: up to its end. */
static bool find_jpeg(int file, bool is_video, enum picture_detail detail,
                      uint32_t *place, uint32_t *size)
{
    if (is_video)
        return detail == PICTURE_FINE && find_first_frame(file, place, size);
    if (detail == PICTURE_ROUGH)
        return exif_find_thumbnail(file, place, size);
    *place = *size = 0;
    return true;
}

bool picture_load(const struct shot *shot, enum picture_detail detail,
                  int width, int height, void *work, size_t work_size,
                  struct loaded_picture *picture)
{
    struct bitmap bitmap = { .width = width, .height = height, .data = work };
    char path[MAX_PATH];
    uint32_t place, size;
    int file, result = 0;

    roll_path(shot, path);
    file = rb->open(path, O_RDONLY);
    if (file < 0)
        return false;
    if (find_jpeg(file, shot->is_video, detail, &place, &size) &&
        rb->lseek(file, place, SEEK_SET) == (off_t)place)
        result = clip_jpeg_fd(file, 0, size, &bitmap, work_size,
                                  FORMAT_NATIVE | FORMAT_RESIZE |
                                  FORMAT_KEEP_ASPECT, &format_native);
    rb->close(file);
    if (result <= 0)
        return false;
    picture->pixels = (fb_data *)bitmap.data;
    picture->width = bitmap.width;
    picture->height = bitmap.height;
    return true;
}
