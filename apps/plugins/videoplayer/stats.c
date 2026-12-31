/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: playback statistics for development builds, two lines
 * every 10 s while playing and at the end of a file (end= instead of t=):
 *   pics t=S shown=N drop=N late=N/MS dec=AVG/MAX lcd=AVG idle=PCT [bad=N]
 *   sound t=S under=N/MS low=MS/MS cpu=PCT [c1=PCT/PCT] read=MAX/N lat=MS+MS
 * late: pictures shown over half a frame after their time / the worst;
 * dec: ms to decode a picture for the screen (with those dropped on the
 * way and the reads); lcd: ms per screen update; idle and cpu: shares of
 * the playback loop's time spent waiting and on the sound. under: sound
 * underruns / ms of silence they played; low: the least sound left in the
 * ring / what it holds; c1: the second core's share of the time in the
 * sound decoder / the loop's share waiting for it; read: the slowest file
 * read (ms) / reads over 20 ms; lat: the output's latency (Bluetooth's) +
 * the menu's delay. No sound line without sound.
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
#include "stats.h"
#include "worker.h"
#ifdef YP3_DEV
#include "mmio-sl6801.h"
#endif
#ifdef HAVE_DEVLOG
#define REPORT(...) rb->dev_msg("video", __VA_ARGS__)
#else
#define REPORT(fmt, ...) DEBUGF("video " fmt "\n", __VA_ARGS__)
#endif

#define REPORT_EVERY    (10 * HZ)
#define STALL_US        20000

static struct {
    long start, last_report;
    uint64_t sum[ST_COUNT];
    uint32_t count[ST_COUNT], max[ST_COUNT];
    uint32_t stalls;
    uint32_t worker_base;                   /* worker_busy_us() at the start */
    uint32_t late;
    int32_t late_max;
    /* the mixer's, from its callback */
    volatile uint32_t underruns, silent_frames, low_frames;
    volatile bool silent;
} stats;

void stats_begin(void)
{
    rb->memset(&stats, 0, sizeof(stats));
    stats.low_frames = UINT32_MAX;
    stats.start = stats.last_report = *rb->current_tick;
    stats.worker_base = worker_busy_us();
}

uint32_t stats_us(void)
{
#ifdef YP3_DEV
    return sl6801_us();
#else
    return *rb->current_tick * (1000000 / HZ);
#endif
}

void stats_time(enum stats_time what, uint32_t started)
{
    uint32_t us = stats_us() - started;

    stats.sum[what] += us;
    stats.count[what]++;
    stats.max[what] = MAX(stats.max[what], us);
    if (what == ST_READ && us >= STALL_US)
        stats.stalls++;
}

void stats_late(int32_t late_ms, uint32_t frame_ms)
{
    if (late_ms > (int32_t)frame_ms / 2)
        stats.late++;
    stats.late_max = MAX(stats.late_max, late_ms);
}

void stats_sound_left(uint32_t frames)
{
    stats.silent = false;
    if (frames < stats.low_frames)
        stats.low_frames = frames;
}

void stats_seek(uint32_t ms, uint32_t picture_ms, int skipped, uint32_t started)
{
    REPORT("seek to=%lu pic=%lu skipped=%d ms=%lu", (unsigned long)ms,
           (unsigned long)picture_ms, skipped,
           (unsigned long)(stats_us() - started) / 1000);
}

void stats_underrun(void)
{
    if (!stats.silent)
        stats.underruns++;
    stats.silent = true;
    stats.silent_frames += MIX_FRAME_SAMPLES;
}

/* Tenths of a ms per event */
static unsigned avg10(enum stats_time what)
{
    return stats.count[what] ? stats.sum[what] / stats.count[what] / 100 : 0;
}

/* The second core: its share of the time in the decoder, and this core's
 * waiting for it */
static void describe_worker(char *buf, size_t size, long now, uint64_t total)
{
    const uint32_t busy = worker_busy_us();
    const uint64_t elapsed = (uint64_t)(now - stats.start) * (1000000 / HZ);

    if (busy < stats.worker_base)
        stats.worker_base = 0;          /* restarted, for another track */
    if ((busy != stats.worker_base || stats.count[ST_DECODER]) && elapsed &&
        total)
        rb->snprintf(buf, size, " c1=%u/%u",
                     (unsigned)((busy - stats.worker_base) * 100ull / elapsed),
                     (unsigned)(stats.sum[ST_DECODER] * 100 / total));
}

static void report_sound(const char *time, long now, uint64_t total,
                         uint32_t ring_ms, int latency_ms, int delay_ms)
{
    const unsigned rate = rb->mixer_get_frequency();
    const unsigned share = total ? stats.sum[ST_SOUND] * 100 / total : 0;
    char worker[24] = "", low[12] = "-";

    describe_worker(worker, sizeof(worker), now, total);
    if (stats.low_frames != UINT32_MAX)
        rb->snprintf(low, sizeof(low), "%u",
                     (unsigned)((uint64_t)stats.low_frames * 1000 / rate));
    REPORT("sound %s under=%u/%u low=%s/%u cpu=%u%s read=%u/%u lat=%d%+d", time,
           (unsigned)stats.underruns,
           (unsigned)((uint64_t)stats.silent_frames * 1000 / rate), low,
           (unsigned)ring_ms, share, worker,
           (unsigned)(stats.max[ST_READ] + 500) / 1000, (unsigned)stats.stalls,
           latency_ms, delay_ms);
}

void stats_report(bool end, uint32_t shown, uint32_t dropped, uint32_t bad,
                  uint32_t ring_ms, int latency_ms, int delay_ms)
{
    const long now = *rb->current_tick;
    char time[16], extra[16] = "";

    if (!end && TIME_BEFORE(now, stats.last_report + REPORT_EVERY))
        return;
    stats.last_report = now;
    rb->snprintf(time, sizeof(time), "%s=%ld", end ? "end" : "t",
                 (now - stats.start) / HZ);

    const uint64_t total = stats.sum[ST_VIDEO] + stats.sum[ST_SOUND] +
                           stats.sum[ST_LCD] + stats.sum[ST_WAIT];
    const unsigned idle = total ? stats.sum[ST_WAIT] * 100 / total : 0;
    const unsigned decode = avg10(ST_VIDEO), lcd = avg10(ST_LCD);
    if (bad)
        rb->snprintf(extra, sizeof(extra), " bad=%u", (unsigned)bad);
    REPORT("pics %s shown=%u drop=%u late=%u/%d dec=%u.%u/%u lcd=%u.%u "
           "idle=%u%s", time, (unsigned)shown, (unsigned)dropped,
           (unsigned)stats.late, (int)stats.late_max, decode / 10, decode % 10,
           (unsigned)(stats.max[ST_VIDEO] + 500) / 1000, lcd / 10, lcd % 10,
           idle, extra);
    if (ring_ms)
        report_sound(time, now, total, ring_ms, latency_ms, delay_ms);
}
