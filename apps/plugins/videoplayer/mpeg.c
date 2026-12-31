/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * MPEG-1/2 video with mpegplayer's libmpeg2, on frame buffers of our own:
 * two, or three when there is room for B pictures (without, they are
 * skipped). Shown pictures go straight to the screen.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "plugin.h"
#include "mpegplayer/libmpeg2/mpeg2dec_config.h"
#include "mpegplayer/libmpeg2/mpeg2.h"
#include "videoplayer.h"
#include "mpeg.h"

/* Interlaced MPEG-2 has whole macroblocks in each field. Where memory is
 * short, videos are made for the player: they have no fields. */
#ifdef HAVE_VIDEOPLAYER_MPG
#define ROW_ALIGN   32
#else
#define ROW_ALIGN   16
#endif

struct frame {
    uint8_t *yuv[3];
    bool used;
};

static mpeg2dec_t *dec;
static const mpeg2_info_t *info;
static struct frame frames[3];
static int nframes;
static uint32_t frame_bytes;            /* luma bytes a frame holds */
static uint8_t *fake_yuv[3];            /* a skipped B picture's "buffer" */
static int references;                  /* I and P pictures since the start or
                                           a seek, up to 2 */
static uint32_t last_ms;                /* the last picture's time */
static uint32_t last_ticks;             /* and its rest, at 27 MHz */
static uint32_t last_fields;            /* how long it shows */
static uint32_t field_ticks = 540000;
static const struct frame *shown;      /* the last picture shown */
static int width, chroma_width;               /* coded sizes of the shown one */
static const uint8_t *setup;            /* a sequence header, if the file gives
                                           one */
static int setup_len;
static bool bad_size;                   /* pictures larger than the frames */
static bool no_memory;                  /* an allocation of libmpeg2's failed */

/* libmpeg2's memory: only its decoder state and chunk buffer, as the
 * frame buffers are ours. Zeroed: mpeg2_init() leaves fields (the frame
 * buffer ids, the matrices' scaled flags) as they come. */
void *mpeg2_malloc(unsigned size, mpeg2_alloc_t reason)
{
    (void)reason;
    void *p = player_alloc(size);
    if (p)
        rb->memset(p, 0, size);
    else
        no_memory = true;
    return p;
}

void *mpeg2_bufalloc(unsigned size, mpeg2_alloc_t reason)
{
    return mpeg2_malloc(size, reason);
}

void mpeg2_mem_reset(void)
{
}

static bool add_frame(void)
{
    struct frame *frame = &frames[nframes];
    uint8_t *luma = player_alloc(frame_bytes + frame_bytes / 2);
    if (!luma)
        return false;
    frame->yuv[0] = luma;
    frame->yuv[1] = luma + frame_bytes;
    frame->yuv[2] = luma + frame_bytes + frame_bytes / 4;
    frame->used = false;
    nframes++;
    return true;
}

/* The stream's end makes the decoder forget it */
static void feed_setup(void)
{
    if (setup_len > 0)
        mpeg2_buffer(dec, (uint8_t *)setup, (uint8_t *)setup + setup_len);
}

bool mpeg_init(const uint8_t *extra, int extra_len, int width, int height)
{
    no_memory = false;
    dec = mpeg2_init();
    if (!dec || no_memory)
        return false;
    info = mpeg2_info(dec);
    nframes = 0;
    shown = NULL;
    references = 0;
    last_ms = last_ticks = last_fields = 0;
    bad_size = false;
    /* two frames now, for the size the container says (in macroblocks) */
    frame_bytes = ALIGN_UP(width, 16) * ALIGN_UP(height, ROW_ALIGN);
    if (!frame_bytes || !add_frame() || !add_frame())
        return false;
    fake_yuv[0] = frames[0].yuv[0];
    fake_yuv[1] = frames[0].yuv[1];
    fake_yuv[2] = frames[0].yuv[2];
    setup = extra;
    setup_len = extra_len;
    feed_setup();
    return true;
}

int mpeg_frames(void)
{
    return nframes;
}

/* At a sequence header: it must fit the frames; a third one for B
 * pictures if the memory allows by now */
static bool setup_frames(const mpeg2_sequence_t *sequence)
{
    uint32_t luma = sequence->width * sequence->height;

    /* (more chroma: not 4:2:0) */
    if (sequence->chroma_width * sequence->chroma_height * 4 > luma ||
        luma > frame_bytes)
        return false;
    if (nframes == 2)
        add_frame();
    if (sequence->frame_period)
        field_ticks = sequence->frame_period / 2;
    return true;
}

void mpeg_reset(void)
{
    mpeg2_reset(dec, false);
    feed_setup();
    for (int i = 0; i < nframes; i++)
        frames[i].used = false;
    references = 0;
    shown = NULL;
}

void mpeg_feed(const uint8_t *data, uint32_t size, uint32_t ms)
{
    static const uint8_t seq_end[4] = { 0, 0, 1, 0xb7 };

    if (!data)
    {
        /* the end: the last reference picture comes out */
        data = seq_end;
        size = sizeof(seq_end);
    }
    else if (ms != NO_TIME)
        mpeg2_tag_picture(dec, ms, 0);
    mpeg2_buffer(dec, (uint8_t *)data, (uint8_t *)data + size);
}

static void release(const mpeg2_fbuf_t *buffer)
{
    if (buffer && buffer->id)
        ((struct frame *)buffer->id)->used = false;
}

/* A new picture starts: give it a frame (or skip it) */
static void start_picture(void)
{
    int type = info->current_picture->flags & PIC_MASK_CODING_TYPE;
    /* a B picture lies between two others */
    bool skip = type == PIC_FLAG_CODING_TYPE_B ?
                references < 2 || nframes < 3 :
                references == 0 && type != PIC_FLAG_CODING_TYPE_I;

    /* an I or P picture ends the oldest reference's use now. One from before
     * a seek may be in use again. */
    if (references == 2)
        release(info->discard_fbuf);
    if (!skip && references < 2)
        references++;
    mpeg2_skip(dec, skip);
    if (!skip)
    {
        /* not the one on screen if there is another: it may be redrawn */
        struct frame *frame = NULL;
        for (int i = 0; i < nframes; i++)
            if (!frames[i].used && (!frame || frame == shown))
                frame = &frames[i];
        if (frame)
        {
            frame->used = true;
            mpeg2_set_buf(dec, frame->yuv, frame);
            return;
        }
    }
    /* nothing will be written there */
    mpeg2_set_buf(dec, fake_yuv, NULL);
}

/* BT.601 studio range to the screen's RGB565 */
static inline fb_data yuv_pixel(int y, int rv, int guv, int bu)
{
    y = (y - 16) * 298;
    return FB_RGBPACK(CLIP8(y + rv, 8), CLIP8(y + guv, 8), CLIP8(y + bu, 8));
}

/* One row of the picture, from sample x on. Inlined, so a constant shift
 * and line == 0 make fast loops: at full size two pixels share a chroma
 * sample. */
static inline __attribute__((always_inline))
void convert_row(fb_data *p, int step, const uint8_t *yr, const uint8_t *ur,
                 const uint8_t *vr, int x, int end, int shift, int line)
{
    while (x < end)
    {
        int cx = shift ? x : x >> 1;
        int d = ur[cx] - 128, e = vr[cx] - 128;
        int rv = 409 * e + 128, guv = 128 - 100 * d - 208 * e;
        int bu = 516 * d + 128;
        if (shift)      /* the 2x2 average */
        {
            const uint8_t *s = yr + 2 * x;
            int y = (s[0] + s[1] + s[width] + s[width + 1] + 2) >> 2;
            put_pixel(p, yuv_pixel(y, rv, guv, bu), line);
            p += step;
            x++;
            continue;
        }
        do
        {
            put_pixel(p, yuv_pixel(yr[x], rv, guv, bu), line);
            p += step;
            x++;
        } while ((x & 1) && x < end);
    }
}

static void convert(const struct frame *frame,
                    const struct video_target *target)
{
    const int x = target->crop_x, end = x + target->disp_w;

    for (int row = 0; row < target->disp_h; row++)
    {
        int source_y = (row + target->crop_y) << target->shift;
        const uint8_t *yr = frame->yuv[0] + source_y * width;
        const uint8_t *ur = frame->yuv[1] + (source_y >> 1) * chroma_width;
        const uint8_t *vr = frame->yuv[2] + (source_y >> 1) * chroma_width;
        fb_data *to = target->row0 + row * target->dy;
        if (target->shift)   /* (never zoomed) */
            convert_row(to, target->dx, yr, ur, vr, x, end, 1, 0);
        else if (target->pair)
            convert_row(to, target->dx, yr, ur, vr, x, end, 0, target->pair);
        else
            convert_row(to, target->dx, yr, ur, vr, x, end, 0, 0);
        video_put_row(0, row, target->disp_w);
    }
}

static bool show_picture(video_layout_fn *layout, const struct frame *frame)
{
    width = info->sequence->width;
    chroma_width = info->sequence->chroma_width;
    const struct video_target *target = layout(info->sequence->picture_width,
                                          info->sequence->picture_height);
    if (!target || target->shift > 1)
        return false;
    convert(frame, target);
    return true;
}

/* The time of a picture that comes out, skipped or not: its own, or the end
 * of the one before it */
static void count_time(const mpeg2_picture_t *picture)
{
    if (picture->flags & PIC_FLAG_TAGS)
    {
        last_ms = picture->tag;
        last_ticks = 0;
    }
    else
    {
        last_ticks += last_fields * field_ticks;
        last_ms += last_ticks / 27000;
        last_ticks %= 27000;
    }
    last_fields = picture->nb_fields;
}

/* A picture has been decoded: the one that is due now, if there is one, to
 * the screen */
static bool finish_picture(video_layout_fn *layout, bool show, bool is_slice)
{
    const mpeg2_picture_t *picture = info->display_picture;
    const mpeg2_fbuf_t *buffer = info->display_fbuf;
    const bool ready = buffer && buffer->id && picture &&
                       !(picture->flags & PIC_FLAG_SKIP);

    if (picture)
        count_time(picture);
    if (ready)
    {
        shown = buffer->id;
        if (show)
            show_picture(layout, shown);
    }
    /* a B picture is done with once shown; an I or P picture's
       discard was its start's, whose frame holds another now */
    if (!is_slice || (info->current_picture->flags & PIC_MASK_CODING_TYPE) ==
                     PIC_FLAG_CODING_TYPE_B)
        release(info->discard_fbuf);
    return ready;
}

bool mpeg_next(video_layout_fn *layout, bool show, uint32_t *ms)
{
    for (;;)
    {
        mpeg2_state_t state = mpeg2_parse(dec);
        switch (state)
        {
        case STATE_BUFFER:
            return false;
        case STATE_SEQUENCE:
            /* (the sequence header turns custom frames off again) */
            mpeg2_custom_fbuf(dec, 1);
            bad_size = !setup_frames(info->sequence);
            break;
        case STATE_PICTURE:
            if (bad_size)   /* no room for it: skip every picture */
            {
                mpeg2_skip(dec, 1);
                mpeg2_set_buf(dec, fake_yuv, NULL);
                break;
            }
            start_picture();
            break;
        case STATE_SLICE:
        case STATE_END:
        case STATE_INVALID_END:
            if (finish_picture(layout, show, state == STATE_SLICE))
            {
                *ms = last_ms;
                return true;
            }
            break;
        default:
            break;
        }
    }
}

bool mpeg_redraw(video_layout_fn *layout)
{
    return shown && show_picture(layout, shown);
}
