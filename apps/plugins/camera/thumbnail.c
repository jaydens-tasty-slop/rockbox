/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "thumbnail.h"
#include "exif.h"
#include "sim/jpeg_encoder.h"

#define QUALITY 70

size_t thumbnail_make(struct rect picture, void *memory, size_t size)
{
#ifdef HAVE_LCD_PALETTE
    (void)picture;                      /* the framebuffer has no colours */
    (void)memory;
    (void)size;
    return 0;
#else
    const struct viewport *vp = rb->lcd_set_viewport(NULL);
    const int stride = vp->buffer->stride;
    const struct jpeg_picture shape = { picture.w, picture.h, QUALITY };
    struct jpeg_output output = {
        .buffer = memory, .size = MIN(size, EXIF_MOST_THUMBNAIL)
    };
    struct jpeg_encoder encoder;

    jpeg_begin(&encoder, &output, &shape);
    jpeg_add_rows(&encoder, vp->buffer->fb_ptr + picture.y * stride +
                  picture.x, stride, picture.h);
    return jpeg_end(&encoder) ? output.used : 0;
#endif
}
