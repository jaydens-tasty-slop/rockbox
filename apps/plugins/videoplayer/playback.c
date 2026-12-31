/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: the clock, pictures and seeking. Pictures follow the
 * sound's clock.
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
#include "player.h"
#include "sound.h"
#include "stats.h"
#include "subs.h"

#define SEEK_STEP_MS    10000
#define SCAN_STEP       (HZ / 6)        /* a new picture while scanning */
#define SCAN_RAMP       (HZ * 3 / 2)    /* then the speed doubles */
#define SCAN_MAX_SHIFT  4               /* up to 32x */
#define MAX_LATE        5       /* show at least every 6th picture */
#define SEEK_DECODE_MAX 600     /* pictures decoded to reach a seek's */

struct movie movie;
struct stream video_stream, audio_stream;
char video_title[64];
uint8_t *video_buffer;
uint32_t video_buffer_size;
struct playback playback;

/* ---- clock ---- */

int sink_latency_ms(void)
{
#ifdef HAVE_BLUETOOTH
    return rb->pcm_sink_latency_ms();
#else
    return 0;
#endif
}

/* Which output: one with a latency of its own is Bluetooth */
int *delay_now(void)
{
    return &settings.audio_delay[sink_latency_ms() > 0];
}

uint32_t clock_ms(void)
{
    if (playback.audio_clock)
    {
        int32_t heard_ms = sound_clock_ms() + *delay_now() - sink_latency_ms();
        heard_ms = MAX(heard_ms, 0);
        if (!sound_drained())
            return heard_ms;
        /* the sound has ended: on with the ticks from there (the output
           still plays its latency's worth) */
        playback.audio_clock = false;
        playback.tick_ms = heard_ms;
        playback.tick_base = *rb->current_tick;
    }
    if (playback.paused || playback.scan_dir)
        return playback.tick_ms;
    return playback.tick_ms +
           (*rb->current_tick - playback.tick_base) * (1000 / HZ);
}

void boost(bool on)
{
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(on);
#else
    (void)on;
#endif
}

/* Hold the clock (paused or scanning) or let it go on */
static void hold_clock(bool hold)
{
    if (hold)
    {
        playback.tick_ms = clock_ms();
        playback.audio_clock = false;
    }
    else
    {
        playback.tick_base = *rb->current_tick;
        playback.audio_clock = audio_track >= 0 && !sound_drained();
    }
    if (audio_track >= 0)
        sound_play(!hold);
}

void set_paused(bool paused)
{
    if (paused == playback.paused)
        return;
    if (!playback.scan_dir)
        hold_clock(paused);
    playback.paused = paused;
    boost(!paused);
}

/* ---- pictures ---- */

static struct osd_state osd_now(void)
{
    struct osd_state state = {
        .title = video_title,
        .pos = playback.pos,
        .duration = movie.duration,
        .paused = playback.paused,
        .seeking = playback.seeking || playback.scan_dir,
        .seek_ms = playback.scan_dir ? playback.scan_ms : playback.seek_ms,
        .seek_from = playback.seek_from,
        .chapters = movie.chapters,
        .nchapters = movie.nchapters,
        .captions = subs_count() ? 1 + (subs_selected() >= 0) : 0,
        .caption = playback.scan_dir ? NULL : subs_at(playback.pos),
    };
    if (playback.scan_dir)
    {
        int shift = MIN((*rb->current_tick - playback.scan_start) / SCAN_RAMP,
                        SCAN_MAX_SHIFT);
        state.scan = playback.scan_dir * (2 << shift);
    }
    return state;
}

static void draw_osd(void)
{
    const struct osd_state state = osd_now();
#ifdef VIDEO_KEEP_BARS
    playback.osd_drawn = osd_draw(&state, playback.bars_kept);
    playback.bars_kept = false;
#else
    playback.osd_drawn = osd_draw(&state, false);
#endif
}

/* The decoded picture into the frame buffer. Under resting bars every other
 * one leaves them as they are: they took a sixth of the time. */
static void draw_streamed(void)
{
#ifdef VIDEO_KEEP_BARS
    const struct osd_state state = osd_now();
    int top, bottom;

    playback.bars_kept = playback.osd_drawn &&
                         osd_keep_bars(&state, &top, &bottom) &&
                         video_redraw_between(top, bottom);
    if (playback.bars_kept)
        return;
#endif
    if (playback.osd_drawn)
        video_clear();
    video_redraw();
}

/* Feed MPEG data on. Returns false at the end. */
static bool feed(void)
{
    struct packet packet;

    if (video_stream.left == 0)
    {
        if (playback.fed_end)
            return false;
        if (!movie.ops->next(&movie, &video_stream, &packet))
        {
            video_feed(NULL, 0, 0);
            playback.fed_end = true;
            return true;
        }
        playback.feed_ms = movie.pts || playback.need_time ? packet.ms
                                                           : NO_TIME;
        playback.need_time = false;
        return true;
    }
    int32_t bytes = demux_read(&video_stream, video_buffer,
                               MIN(video_stream.left, video_buffer_size));
    if (bytes <= 0)
        demux_skip(&video_stream);
    else
        video_feed(video_buffer, bytes, playback.feed_ms);
    playback.feed_ms = NO_TIME;
    return true;
}

/* The next picture of an MPEG stream: see decode_next() */
static bool decode_streamed(uint32_t from_ms, int max_skip, uint32_t *ms,
                            int *skipped)
{
    for (;;)
    {
        if (!video_next(false, ms))
        {
            if (!feed())
                return false;
            continue;
        }
        if (*ms + playback.frame_ms / 2 < from_ms && max_skip-- > 0)
        {
            ++*skipped;
            continue;
        }
        draw_streamed();
        return true;
    }
}

/* The next picture that is a packet by itself: see decode_next() */
static bool decode_packet(uint32_t from_ms, int max_skip, uint32_t *ms,
                          int *skipped)
{
    struct packet packet;

    while (movie.ops->next(&movie, &video_stream, &packet))
    {
        if (packet.size == 0 || packet.size > video_buffer_size ||
            (packet.ms + playback.frame_ms / 2 < from_ms && max_skip-- > 0))
        {
            if (packet.size)
                ++*skipped;
            demux_skip(&video_stream);
            continue;
        }
        /* at the file's word offset: whole sectors then go straight in
           by DMA (unaligned ones take a bounce buffer) */
        uint8_t *data = video_buffer +
                        (rb->lseek(video_stream.fd, 0, SEEK_CUR) & 3);
        if (demux_read(&video_stream, data, packet.size) !=
                (int32_t)packet.size ||
            !video_decode(data, packet.size))
        {
            playback.bad++;
            continue;
        }
        *ms = packet.ms;
        return true;
    }
    return false;
}

/* The next picture into the frame buffer, skipping (up to max_skip of)
 * those that would show before from_ms; *skipped counts them. Returns
 * false at the end. */
static bool decode_next(uint32_t from_ms, int max_skip, uint32_t *ms,
                        int *skipped)
{
    *skipped = 0;
    if (video_streamed())
        return decode_streamed(from_ms, max_skip, ms, skipped);
    if (playback.osd_drawn)
        video_clear();
    return decode_packet(from_ms, max_skip, ms, skipped);
}

void next_picture(void)
{
    const uint32_t now = clock_ms(), started = stats_us();
    uint32_t from = 0, ms;
    int skipped;

    if (playback.late_run < MAX_LATE && now > playback.frame_ms)
        from = now - playback.frame_ms;
    if (!decode_next(from, MAX_LATE - playback.late_run, &ms, &skipped))
    {
        playback.video_end = true;
        return;
    }
    playback.dropped += skipped;
    playback.late_run = skipped ? playback.late_run + skipped : 0;
    playback.pending = true;
    playback.pending_ms = ms;
    const uint32_t shown_pos = playback.pos;
    playback.pos = ms;     /* the OSD as it will be */
    draw_osd();
    playback.pos = shown_pos;
    stats_time(ST_VIDEO, started);
}

void present(void)
{
    uint32_t started = stats_us();
    rb->lcd_update();
    stats_time(ST_LCD, started);
    playback.pos = playback.pending_ms;
    playback.pending = false;
    playback.shown++;
}

void refresh(void)
{
    if (playback.osd_drawn)
        video_clear();
    video_redraw();
    draw_osd();
    rb->lcd_update();
}

void refresh_if_paused(void)
{
    if (playback.paused)
        refresh();
}

void pause_to(bool paused)
{
    if (playback.pending)
        present();
    set_paused(paused);
    osd_pop();
    osd_show_bars();
    refresh_if_paused();
}

bool restart_at(uint32_t ms)
{
    const uint32_t started = stats_us();
    uint32_t keyframe_ms, picture_ms;
    int skipped;

    if (!movie.ops->seek(&movie, &video_stream,
                         audio_track >= 0 ? &audio_stream : NULL,
                         subs_stream(), ms, &keyframe_ms))
        return false;
    video_reset();
    playback.video_end = playback.fed_end = playback.pending = false;
    playback.need_time = true;
    playback.late_run = 0;
    subs_seek(ms);
    if (audio_track >= 0)
    {
        sound_reset(ms);
        sound_fill(&movie, &audio_stream);
    }
    if (decode_next(ms, SEEK_DECODE_MAX, &picture_ms, &skipped))
    {
        playback.pos = MAX(picture_ms, ms);
        draw_osd();
        rb->lcd_update();
    }
    else
        playback.video_end = true;
    stats_seek(ms, playback.video_end ? 0 : picture_ms, skipped, started);
    playback.tick_ms = playback.pos;
    playback.tick_base = *rb->current_tick;
    playback.audio_clock = audio_track >= 0 && !playback.paused &&
                           !playback.scan_dir;
    if (playback.audio_clock)
        sound_play(true);
    return true;
}

/* ---- seeking ---- */

uint32_t clamp_ms(int64_t ms)
{
    if (ms < 0)
        return 0;
    if (movie.duration && ms >= movie.duration)
        return movie.duration > playback.frame_ms ?
               movie.duration - playback.frame_ms : 0;
    return ms;
}

#ifdef HAVE_TOUCHSCREEN
/* Aim a seek at ms (it goes once the finger or the taps rest) */
void seek_to(uint32_t ms)
{
    if (!playback.seeking)
    {
        playback.seeking = true;
        playback.seek_from = playback.pos;
    }
    playback.seek_ms = clamp_ms(ms);
    playback.seek_tick = *rb->current_tick;
    refresh_if_paused();
}
#endif

void seek_tap(int direction)
{
    if (!playback.seeking)
    {
        playback.seeking = true;
        playback.seek_ms = playback.seek_from = playback.pos;
    }
    playback.seek_ms = clamp_ms((int64_t)playback.seek_ms +
                                direction * SEEK_STEP_MS);
    playback.seek_tick = *rb->current_tick;
    osd_seek_hint(direction);
    osd_show_bars();
}

void scan_start(int direction)
{
    if (!playback.paused)
        hold_clock(true);
    playback.scan_dir = direction;
    playback.scan_ms = playback.seeking ? playback.seek_ms : playback.pos;
    playback.seeking = false;
    playback.scan_start = playback.scan_tick = *rb->current_tick;
    playback.scan_next = playback.scan_start;
    osd_seek_hint(direction);
    osd_show_bars();
}

/* On with the scan: a keyframe's picture now and then */
void scan_step(void)
{
    long now = *rb->current_tick;
    uint32_t keyframe_ms, ms;
    int skipped;

    if (TIME_BEFORE(now, playback.scan_next))
        return;
    int shift = MIN((now - playback.scan_start) / SCAN_RAMP, SCAN_MAX_SHIFT);
    int32_t step = (2 << shift) * (now - playback.scan_tick) * (1000 / HZ);
    playback.scan_tick = now;
    playback.scan_ms = clamp_ms((int64_t)playback.scan_ms +
                                playback.scan_dir * step);
    osd_seek_hint(playback.scan_dir);
    if (movie.ops->seek(&movie, &video_stream, NULL, NULL, playback.scan_ms,
                        &keyframe_ms))
    {
        video_reset();
        playback.fed_end = false;
        playback.need_time = true;
        if (decode_next(0, 0, &ms, &skipped))
            playback.pos = ms;
    }
    draw_osd();
    rb->lcd_update();
    playback.scan_next = *rb->current_tick + SCAN_STEP;
}

bool scan_end(void)
{
    uint32_t ms = playback.scan_ms;
    playback.scan_dir = 0;
    return restart_at(ms);
}
