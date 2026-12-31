/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The demuxers on the PC: each file is read from end to end, then sought in
 * all over; what comes after a seek has to be what came there before.
 *
 *     demux_test FILE...          checks them, and prints a sum of all that
 *                                 came out of each: for a diff of two
 *                                 versions of a demuxer
 *     demux_test -d COUNT FILE... COUNT damaged copies of each instead,
 *                                 always the same ones: nothing in them
 *                                 has to be found again, but the sanitizer
 *                                 watches
 */
#define _GNU_SOURCE
#include <stdlib.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "plugin.h"
#include "../demux.h"
#include "../videoplayer.h"

#define SEEKS       60
#define PACKETS_MAX 200000

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("%s, line %d: %s\n", file_name, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

static const char *file_name;
static uint32_t sum;

/* What a packet was: enough to know it again */
struct seen {
    uint32_t ms, size, data;
    bool key;
};
static struct seen seen[MAX_TRACKS][PACKETS_MAX];
static int seen_count[MAX_TRACKS];

static struct { void *memory; } allocated[256];
static int allocated_count;

void *player_alloc(size_t size)
{
    void *memory = malloc(size);
    memset(memory, 0xa5, size);
    CHECK(allocated_count < (int)ARRAYLEN(allocated));
    allocated[allocated_count++].memory = memory;
    return memory;
}

static void free_all(void)
{
    while (allocated_count > 0)
        free(allocated[--allocated_count].memory);
}

static off_t file_size(int fd)
{
    return lseek(fd, 0, SEEK_END);
}

static size_t copy_string(char *dst, const char *src, size_t size)
{
    snprintf(dst, size, "%s", src);
    return strlen(src);
}

static const struct plugin_api api = {
    .memset = memset, .snprintf = snprintf, .memcpy = memcpy,
    .memmove = memmove, .memcmp = memcmp, .strcpy = strcpy,
    .strlcpy = copy_string, .strlen = strlen, .strcmp = strcmp,
    .strncmp = strncmp, .lseek = lseek, .read = read, .ffilesize = file_size,
};
const struct plugin_api *rb = &api;

static uint32_t mix(uint32_t hash, const void *data, size_t size)
{
    for (const uint8_t *byte = data; size > 0; size--)
        hash = (hash ^ *byte++) * 16777619;
    return hash;
}

static bool next_packet(struct movie *movie, struct stream *stream,
                        struct seen *packet_seen)
{
    static uint8_t data[65536];
    struct packet packet;
    int32_t got;

    if (!movie->ops->next(movie, stream, &packet))
        return false;
    *packet_seen = (struct seen){ packet.ms, packet.size, 0, packet.key };
    while ((got = demux_read(stream, data, sizeof(data))) > 0)
        packet_seen->data = mix(packet_seen->data, data, got);
    sum = mix(sum, packet_seen, offsetof(struct seen, key));
    sum = mix(sum, &packet.key, 1);
    sum = mix(sum, &packet.dur_ms, sizeof(packet.dur_ms));
    const uint32_t at = movie->ops->tell(stream);
    sum = mix(sum, &at, sizeof(at));
    return true;
}

static bool same(const struct seen *a, const struct seen *b)
{
    return a->size == b->size && a->data == b->data && a->key == b->key;
}

static void read_through(struct movie *movie, int fd, int track, bool sound)
{
    struct stream stream;
    int count = 0;

    demux_stream_init(movie, &stream, fd, track);
    while (count < PACKETS_MAX &&
           next_packet(movie, &stream, &seen[track][count]))
        count++;
    seen_count[track] = count;
    if (sound)
        printf("  track %d %s: %d packets\n", track,
               movie->tracks[track].codec, count);
}

/* The packets after a seek are ones there were, at the same times and in the
 * same order. (An MPEG stream's have their time only here and there.) */
static void check_after(struct movie *movie, struct stream *stream,
                        uint32_t at_most, bool exact)
{
    const struct seen *all = seen[stream->track];
    const int count = seen_count[stream->track];
    struct seen now[3];
    int got = 0;

    while (got < 3 && next_packet(movie, stream, &now[got]))
        got++;
    if (!exact || got == 0)
        return;
    int first = 0;
    for (; first < count; first++)
    {
        int i = 0;
        while (i < got && first + i < count &&
               same(&all[first + i], &now[i]) &&
               all[first + i].ms == now[i].ms)
            i++;
        if (i == got)
            break;
    }
    CHECK(first < count);
    CHECK(now[0].ms <= at_most || first == 0);
}

static void seek_all_over(struct movie *movie, const int *fds, int audio,
                          int text, bool exact)
{
    struct stream streams[3];
    uint32_t length = movie->duration ? movie->duration : 60000;

    /* (an OpenDML file's headers may count its first part only) */
    if (exact && seen_count[movie->video] > 0)
        length = MAX(length,
                     seen[movie->video][seen_count[movie->video] - 1].ms);
    /* no order: an index may have been read only so far */
    for (int i = 0; i < SEEKS; i++)
    {
        const uint32_t ms = (uint64_t)(i * 37 % SEEKS) * length /
                            (SEEKS - 5);
        const bool with_audio = audio >= 0 && i % 3 != 2;
        const bool with_text = text >= 0 && i % 2;
        uint32_t at = 0;

        demux_stream_init(movie, &streams[0], fds[0], movie->video);
        if (audio >= 0)
            demux_stream_init(movie, &streams[1], fds[1], audio);
        if (text >= 0)
            demux_stream_init(movie, &streams[2], fds[2], text);
        const bool found = movie->ops->seek(movie, &streams[0],
                                            with_audio ? &streams[1] : NULL,
                                            with_text ? &streams[2] : NULL,
                                            ms, &at);
        sum = mix(sum, &found, 1);
        if (!found)
            continue;
        sum = mix(sum, &at, sizeof(at));
        check_after(movie, &streams[0], ms, exact);
        if (with_audio)
            check_after(movie, &streams[1], ms, exact);
        if (with_text)
            check_after(movie, &streams[2], ms, false);
    }
}

static void check_file(const int *fds, bool whole)
{
    static struct movie movie;
    int audio = -1, text = -1;

    sum = 2166136261u;
    const int error = demux_open(&movie, fds[0]);
    if (whole)
        printf("%s: %s, %u ms, %u us a picture, %d chapters%s%s\n", file_name,
               error < 0 ? demux_strerror(error) : movie.format,
               movie.duration, movie.frame_us, movie.nchapters,
               movie.title[0] ? ", " : "", movie.title);
    sum = mix(sum, &error, sizeof(error));
    sum = mix(sum, movie.chapters, movie.nchapters * sizeof(uint32_t));
    sum = mix(sum, movie.vextra, movie.vextra_len);
    for (int i = 0; i < movie.ntracks; i++)
    {
        const struct track *track = &movie.tracks[i];
        char label[80];
        demux_track_label(track, label, sizeof(label));
        sum = mix(sum, label, strlen(label));
        sum = mix(sum, track->codec, strlen(track->codec));
        sum = mix(sum, &track->supported, 1);
        if (error < 0 || !track->supported)
            continue;
        if (track->type == TRACK_AUDIO && audio < 0)
            audio = i;
        if (track->type == TRACK_TEXT && text < 0)
            text = i;
        read_through(&movie, fds[0], i, whole);
    }
    if (error >= 0)
        seek_all_over(&movie, fds, audio, text,
                      whole && strncmp(movie.format, "MPEG", 4));
    printf("  %08x\n", sum);
    free_all();
}

/* The file at path in memory, open three times over: each stream reads with
 * a handle of its own */
static size_t open_copy(const char *path, int *fds, uint8_t **data)
{
    char name[32];
    FILE *file = fopen(path, "rb");

    file_name = path;
    CHECK(file);
    fseek(file, 0, SEEK_END);
    const size_t size = ftell(file);
    rewind(file);
    const int memory = memfd_create("video", 0);
    CHECK(memory >= 0 && ftruncate(memory, size) == 0);
    *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, memory, 0);
    CHECK(*data != MAP_FAILED && fread(*data, 1, size, file) == size);
    fclose(file);
    snprintf(name, sizeof(name), "/proc/self/fd/%d", memory);
    for (int i = 0; i < 3; i++)
        CHECK((fds[i] = open(name, O_RDONLY)) >= 0);
    close(memory);
    return size;
}

/* A few bytes of the headers, and of anywhere, changed and put back */
static void check_damaged(const int *fds, uint8_t *data, size_t size,
                          int count)
{
    struct { size_t at; uint8_t was; } changed[12];

    for (int copy = 0; copy < count; copy++)
    {
        srand(copy + 1);
        const int changes = 1 + rand() % ARRAYLEN(changed);
        for (int i = 0; i < changes; i++)
        {
            const size_t within = rand() % 3 ? MIN(size, 2000) : size;
            size_t at = (size_t)rand() % within;
            if (rand() % 3 == 0)
                at = size - 1 - at;     /* (or the index at the end) */
            changed[i].at = at;
            changed[i].was = data[at];
            data[at] = rand() % 2 ? rand() : rand() % 2 ? 0 : 0xff;
        }
        check_file(fds, false);
        for (int i = changes - 1; i >= 0; i--)
            data[changed[i].at] = changed[i].was;
    }
}

int main(int argc, char **argv)
{
    int damaged = 0, first = 1;

    if (argc > 2 && !strcmp(argv[1], "-d"))
    {
        damaged = atoi(argv[2]);
        first = 3;
    }
    for (int i = first; i < argc; i++)
    {
        int fds[3];
        uint8_t *data;
        const size_t size = open_copy(argv[i], fds, &data);
        if (damaged)
            check_damaged(fds, data, size, damaged);
        else
            check_file(fds, true);
        munmap(data, size);
        for (int k = 0; k < 3; k++)
            close(fds[k]);
    }
    return 0;
}
