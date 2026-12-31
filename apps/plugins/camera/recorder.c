/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "recorder.h"

#define CHECKPOINT_TICKS (5 * HZ)
/* So much stays free on the card, for the rest of the player */
#define KEEP_FREE_KIB    1024
/* Sound this far from its place is put right; less is the camera's clock */
#define SOUND_SLACK_MS   200

static struct avi_writer writer;

static struct {
    bool on;
    bool in_picture;                    /* it is being written */
    uint32_t free_kib;
    int milliseconds;                   /* of the last picture or sound */
    long next_checkpoint;
    enum recorder_end end;
} recorder;

/* ---- what the camera gives ---- */

/* The writer can't go on */
static bool stop_writing(void)
{
    if (recorder.end == RECORDER_GOES_ON)
        recorder.end = writer.file.failed ? RECORDER_CARD_FULL
                                          : RECORDER_FILE_FULL;
    return false;
}

/* The number of the frame that a picture of this time belongs to */
static uint32_t frame_at(int milliseconds)
{
    return ((int64_t)milliseconds * writer.format.frames_per_second + 500) /
           1000;
}

static bool catch_up(uint32_t frames)
{
    while (writer.pictures < frames)
        if (!avi_add_missing_picture(&writer))
            return stop_writing();
    return true;
}

static bool take_begin(void *context, int milliseconds)
{
    uint32_t frame = frame_at(milliseconds);

    (void)context;
    recorder.milliseconds = MAX(recorder.milliseconds, milliseconds);
    /* one frame early is a clock's rounding, two are one too many */
    recorder.in_picture = writer.pictures <= frame + 1;
    if (!recorder.in_picture)
        return true;
    return (catch_up(frame) && avi_begin_picture(&writer)) || stop_writing();
}

static bool take_piece(void *context, const void *bytes, size_t size)
{
    (void)context;
    return !recorder.in_picture || avi_add_bytes(&writer, bytes, size) ||
           stop_writing();
}

/* One that broke off is missing: the next one sees to that */
static bool take_end(void *context, size_t bytes, bool whole)
{
    bool written = !recorder.in_picture || avi_end_picture(&writer, whole);

    (void)context;
    (void)bytes;
    recorder.in_picture = false;
    return written || stop_writing();
}

static bool add_silence(int milliseconds)
{
    static const int16_t silence[256];
    int samples = milliseconds * writer.format.samples_per_second / 1000;

    for (; samples > 0; samples -= ARRAYLEN(silence))
        if (!avi_add_sound(&writer, silence,
                           MIN(samples, (int)ARRAYLEN(silence))))
            return stop_writing();
    return true;
}

static bool take_sound(void *context, const int16_t *samples, int count,
                       int milliseconds)
{
    int rate = writer.format.samples_per_second;

    (void)context;
    if (!rate)
        return true;                    /* it wasn't asked for */

    int behind = milliseconds - (int)((uint64_t)writer.samples * 1000 / rate);
    if (behind < -SOUND_SLACK_MS)
        return true;                    /* too much: leave this out */
    if (behind > SOUND_SLACK_MS && !add_silence(behind))
        return false;
    recorder.milliseconds = MAX(recorder.milliseconds, milliseconds);
    return avi_add_sound(&writer, samples, count) || stop_writing();
}

/* ---- */

bool recorder_start(const char *path, const struct camera_mode *mode,
                    int quality, bool sound, uint32_t free_kib,
                    const struct avi_memory *memory)
{
    static const struct camera_output output = {
        .begin = take_begin, .piece = take_piece, .end = take_end,
        .sound = take_sound,
    };
    const struct avi_format format = {
        mode->width, mode->height, mode->frames_per_second,
        sound ? camera_sound_rate() : 0,
    };

    memset(&recorder, 0, sizeof(recorder));
    recorder.free_kib = free_kib;
    recorder.next_checkpoint = *rb->current_tick + HZ;
    if (free_kib <= KEEP_FREE_KIB ||
        !avi_begin(&writer, path, &format, memory))
        return false;
    if (camera_video_begin(quality, format.samples_per_second != 0,
                           &output) != CAMERA_OK) {
        block_file_close(&writer.file);
        rb->remove(path);
        return false;
    }
    recorder.on = true;
    return true;
}

bool recorder_is_on(void)
{
    return recorder.on;
}

enum recorder_end recorder_check(void)
{
    if (recorder.end == RECORDER_GOES_ON &&
        avi_size(&writer) / 1024 + KEEP_FREE_KIB >= recorder.free_kib)
        recorder.end = RECORDER_CARD_FULL;
    if (!TIME_BEFORE(*rb->current_tick, recorder.next_checkpoint)) {
        block_file_checkpoint(&writer.file);
        recorder.next_checkpoint = *rb->current_tick + CHECKPOINT_TICKS;
    }
    return recorder.end;
}

enum avi_result recorder_stop(void)
{
    enum avi_result result;

    if (!recorder.on)
        return AVI_FAILED;
    recorder.on = false;
    camera_video_end();
    if (recorder.in_picture)            /* the camera failed in the middle */
        avi_end_picture(&writer, false);
    if (writer.pictures)                /* the last one stays to the end */
        catch_up(frame_at(recorder.milliseconds) + 1);
    result = avi_finish(&writer);
    if (result == AVI_EMPTY)
        rb->remove(writer.file.path);
    return result;
}

int recorder_seconds(void)
{
    return recorder.milliseconds / 1000;
}

uint32_t recorder_bytes(void)
{
    return avi_size(&writer);
}
