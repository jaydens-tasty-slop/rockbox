/* SPDX-License-Identifier: GPL-2.0-or-later */
/* MPEG video on the PC: each file is decoded from end to end, then sought in
 * all over; the pictures after a seek have to be the ones that were there
 * before, at the same times.
 *
 *     mpeg_test FILE...
 */
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include "plugin.h"
#include "../../testing/check.h"
#include "../mpeg.h"
#include "../videoplayer.h"

#define SEEKS           60
#define AFTER_SEEK      40              /* pictures */
#define PICTURES_MAX    20000
#define OFF_ANY         INT32_MAX

struct shown { uint32_t ms, hash; };

static struct shown all[PICTURES_MAX];
static fb_data screen[512 * 288];
static uint32_t hash;
static void *allocated[16];
static int allocated_count;
static bool need_time;          /* the first packet's, whatever it means */

void *player_alloc(size_t size)
{
    void *memory = malloc(size);
    allocated[allocated_count++] = memory;
    return memory;
}

static off_t file_size(int fd)
{
    return lseek(fd, 0, SEEK_END);
}

static const struct plugin_api api = {
    .memset = memset, .snprintf = snprintf, .memcpy = memcpy,
    .memmove = memmove, .memcmp = memcmp, .strcpy = strcpy,
    .strlen = strlen, .strcmp = strcmp, .strncmp = strncmp, .lseek = lseek,
    .read = read, .ffilesize = file_size,
};
const struct plugin_api *rb = &api;

/* All of a picture into one row after the other */
static const struct video_target *layout(int width, int height)
{
    static struct video_target target;

    if (width * height > (int)ARRAYLEN(screen))
        return NULL;
    target = (struct video_target){
        .row0 = screen, .dx = 1, .dy = width, .disp_w = width,
        .disp_h = height,
    };
    return &target;
}

/* The next picture, as playback.c gets it. Returns false at the end. */
static bool next(struct movie *movie, struct stream *stream, bool *ended,
                 struct shown *shown)
{
    static uint8_t data[16 * 1024];
    static uint32_t ms;
    struct packet packet;

    memset(screen, 0, sizeof(screen));
    while (!mpeg_next(layout, true, &shown->ms))
    {
        if (stream->left == 0)
        {
            if (*ended)
                return false;
            if (movie->ops->next(movie, stream, &packet))
            {
                ms = movie->pts || need_time ? packet.ms : NO_TIME;
                need_time = false;
            }
            else
            {
                mpeg_feed(NULL, 0, 0);
                *ended = true;
            }
            continue;
        }
        const int32_t got = demux_read(stream, data,
                                       MIN(stream->left, sizeof(data)));
        if (got > 0)
            mpeg_feed(data, got, ms);
        ms = NO_TIME;
    }
    hash = 2166136261u;
    for (unsigned i = 0; i < ARRAYLEN(screen); i++)
        hash = (hash ^ screen[i]) * 16777619;
    shown->hash = hash;
    return true;
}

/* Whether a picture was there before, no more than off ms from then. (AVI
 * says when the first is decoded, not when it shows.) */
static bool seen(const struct shown *shown, int count, int off)
{
    for (int i = 0; i < count; i++)
        if (all[i].hash == shown->hash &&
            abs((int32_t)(all[i].ms - shown->ms)) <= off)
            return true;
    return false;
}

static void check_file(const char *path)
{
    static struct movie movie;
    struct stream stream;
    struct shown shown;
    int count = 0, fd = open(path, O_RDONLY), wrong = 0;
    bool ended = false;
    uint32_t at;

    CHECK_NUMBER(demux_open(&movie, fd), DEMUX_OK);
    const struct vformat *format = &movie.tracks[movie.video].video;
    CHECK(mpeg_init(movie.vextra, movie.vextra_len, format->width,
                    format->height));
    demux_stream_init(&movie, &stream, fd, movie.video);
    need_time = true;
    while (count < PICTURES_MAX && next(&movie, &stream, &ended, &all[count]))
        count++;
    CHECK(count > 1);
    if (count <= 1)
        return;
    printf("%s: %d pictures of %d ms, %u to %u ms\n", path, count,
           movie.frame_us / 1000, all[0].ms, all[count - 1].ms);
    CHECK_NEAR(all[count - 1].ms - all[0].ms,
               (count - 1.0) * movie.frame_us / 1000, 2);

    for (int i = 0; i < SEEKS; i++)
    {
        const uint32_t ms = (uint64_t)(i * 37 % SEEKS) * all[count - 1].ms /
                            (SEEKS - 1);

        CHECK(movie.ops->seek(&movie, &stream, NULL, NULL, ms, &at));
        mpeg_reset();
        need_time = true;
        ended = false;
        for (int after = 0; after < AFTER_SEEK &&
             next(&movie, &stream, &ended, &shown); after++)
        {
            CHECK(after > 0 || shown.ms <= MAX(ms, all[0].ms));
            if (!seen(&shown, count, movie.pts ? 1 : OFF_ANY) && wrong++ < 3)
                printf("  sought %u ms: %u ms is another picture\n", ms,
                       shown.ms);
        }
    }
    CHECK_NUMBER(wrong, 0);
    close(fd);
    while (allocated_count > 0)
        free(allocated[--allocated_count]);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        check_file(argv[i]);
    return check_result();
}
