/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: MP4 and QuickTime. The sample tables stay in the file;
 * each is read through a small window.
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
#include "videoplayer.h"
#include "demux.h"

#define BOX(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | \
                         ((uint32_t)(c) << 8) | (uint32_t)(d))
#define TABLE_WINDOW    256     /* bytes of a sample table read at once */
#define MAX_CHAP_REFS   4

struct box {
    uint32_t type;
    uint32_t data, end;         /* end: clipped to the parent's */
};

/* the file handle peek() reads with */
static int rd_fd;

static inline const uint8_t *peek(uint32_t pos, uint32_t len)
{
    return demux_peek(rd_fd, pos, len);
}

static uint32_t u32(uint32_t pos)
{
    const uint8_t *data = peek(pos, 4);
    return data ? demux_rd32be(data) : 0;
}

static uint64_t u64(uint32_t pos)
{
    return ((uint64_t)u32(pos) << 32) | u32(pos + 4);
}

static uint16_t u16(uint32_t pos)
{
    const uint8_t *data = peek(pos, 2);
    return data ? demux_rd16be(data) : 0;
}

static uint8_t u8(uint32_t pos)
{
    const uint8_t *data = peek(pos, 1);
    return data ? data[0] : 0;
}

static void read_string(char *buf, size_t size, uint32_t pos, uint32_t len)
{
    uint32_t count = MIN(len, (uint32_t)size - 1);
    const uint8_t *data = count ? peek(pos, count) : NULL;
    if (!data)
        count = 0;
    rb->memcpy(buf, data, count);
    buf[count] = '\0';
}

/* The box at pos inside a parent ending at limit */
static bool box_at(uint32_t pos, uint32_t limit, struct box *box)
{
    const uint8_t *header = pos + 8 <= limit ? peek(pos, 8) : NULL;
    if (!header)
        return false;
    uint64_t size = demux_rd32be(header);
    box->type = demux_rd32be(header + 4);
    box->data = pos + 8;
    if (size == 1)
    {
        header = pos + 16 <= limit ? peek(pos + 8, 8) : NULL;
        if (!header)
            return false;
        size = ((uint64_t)demux_rd32be(header) << 32) |
               demux_rd32be(header + 4);
        box->data += 8;
    }
    else if (size == 0)         /* it goes on to the end */
        size = limit - pos;
    if (size < box->data - pos)
        return false;
    box->end = size > limit - pos ? limit : pos + size;
    return true;
}

#define FOR_BOXES(parent, box) \
    for (uint32_t pos_ = (parent)->data; box_at(pos_, (parent)->end, &(box)); \
         pos_ = (box).end)

static bool child(const struct box *parent, uint32_t type, struct box *box)
{
    FOR_BOXES(parent, *box)
        if (box->type == type)
            return true;
    return false;
}

/* ---- sample tables ---- */

/* A word of a table's entry; 0 past its end */
static uint32_t entry(int fd, struct mp4_table *table, uint32_t index,
                      int word)
{
    if (index >= table->count || !table->buf)
        return 0;
    if (index < table->first || index >= table->first + table->n)
    {
        const uint32_t count = MIN(table->count - index, (uint32_t)table->cap);
        table->n = 0;
        if (!demux_read_at(fd, table->pos + index * table->size, table->buf,
                           count * table->size))
            return 0;
        table->first = index;
        table->n = count;
    }
    return demux_rd32be(table->buf + (index - table->first) * table->size +
                        4 * word);
}

/* Media time to the movie's ms, and back */
static uint32_t to_ms(const struct mp4_track *media, uint64_t time)
{
    time = time > media->start ? time - media->start : 0;
    return time * 1000 / media->timescale + media->delay_ms;
}

static uint64_t to_media(const struct mp4_track *media, uint32_t ms)
{
    ms = ms > media->delay_ms ? ms - media->delay_ms : 0;
    return (uint64_t)ms * media->timescale / 1000 + media->start;
}

/* On this many samples in a table of runs (stts, ctts): entry *index with
 * *left samples to go, the durations summed into *sum */
static void run_on(int fd, struct mp4_table *table, uint32_t *index,
                   uint32_t *left, uint32_t samples, uint64_t *sum)
{
    for (;;)
    {
        while (!*left && *index + 1 < table->count)
            *left = entry(fd, table, ++*index, 0);
        if (!samples || !*left)
            return;
        uint32_t part = MIN(samples, *left);
        if (sum)
            *sum += (uint64_t)part * entry(fd, table, *index, 1);
        *left -= part;
        samples -= part;
    }
}

/* Into chunk cursor->chunk, its first sample next */
static void enter_chunk(int fd, struct mp4_track *media,
                        struct mp4_cursor *cursor)
{
    struct mp4_table *stsc = &media->t[MP4_STSC];

    while (cursor->stsc + 1 < stsc->count &&
           entry(fd, stsc, cursor->stsc + 1, 0) - 1 <= cursor->chunk)
        cursor->stsc++;
    cursor->chunk_left = entry(fd, stsc, cursor->stsc, 1);
    /* co64: files under 4 GB, the low word */
    cursor->offset = entry(fd, &media->t[MP4_STCO], cursor->chunk, media->co64);
}

/* The cursor's place in the tables of times, on by this many samples */
static void run_times(int fd, struct mp4_track *media,
                      struct mp4_cursor *cursor, uint32_t samples)
{
    run_on(fd, &media->t[MP4_STTS], &cursor->stts, &cursor->stts_left,
           samples, &cursor->dts);
    run_on(fd, &media->t[MP4_CTTS], &cursor->ctts, &cursor->ctts_left,
           samples, NULL);
}

static void advance(int fd, struct mp4_track *media, struct mp4_cursor *cursor,
                    uint32_t samples, uint32_t bytes)
{
    cursor->sample += samples;
    cursor->chunk_left -= samples;
    cursor->offset += bytes;
    run_times(fd, media, cursor, samples);
}

static bool is_key(int fd, struct mp4_track *media, struct mp4_cursor *cursor)
{
    struct mp4_table *stss = &media->t[MP4_STSS];

    if (!stss->count)
        return true;    /* no table: every sample is */
    while (cursor->stss < stss->count)
    {
        uint32_t key = entry(fd, stss, cursor->stss, 0) - 1;
        if (key >= cursor->sample)
            return key == cursor->sample;
        cursor->stss++;
    }
    return false;
}

/* The number of sync samples up to this one (`before`: before it) */
static uint32_t count_keys(int fd, struct mp4_table *stss, uint32_t sample,
                           bool before)
{
    uint32_t low = 0, high = stss->count;

    while (low < high)
    {
        const uint32_t mid = (low + high) / 2;
        const uint32_t key = entry(fd, stss, mid, 0) - 1;
        if (key < sample || (key == sample && !before))
            low = mid + 1;
        else
            high = mid;
    }
    return low;
}

/* The cursor on the start of the sample's chunk (sound read a chunk at a
 * time) or on the first of the samples in it that are read one by one; past
 * the end if there is no such sample */
static void find_chunk(int fd, struct mp4_track *media,
                       struct mp4_cursor *cursor, uint32_t sample)
{
    struct mp4_table *stsc = &media->t[MP4_STSC];
    const uint32_t chunks = media->t[MP4_STCO].count;
    uint64_t first = 0;

    cursor->sample = media->samples;
    for (uint32_t i = 0; i < stsc->count; i++)
    {
        const uint32_t chunk = entry(fd, stsc, i, 0) - 1;
        const uint32_t per_chunk = entry(fd, stsc, i, 1);
        const uint32_t next = i + 1 < stsc->count ?
                              entry(fd, stsc, i + 1, 0) - 1 : chunks;
        if (next <= chunk || next > chunks || !per_chunk)
            continue;
        const uint64_t span = (uint64_t)(next - chunk) * per_chunk;
        if (sample - first < span)
        {
            cursor->stsc = i;
            cursor->chunk = chunk + (sample - first) / per_chunk;
            cursor->sample = sample - (sample - first) % per_chunk;
            enter_chunk(fd, media, cursor);
            return;
        }
        first += span;
    }
}

/* stream on the sample (sound read a chunk at a time: on its chunk's
 * start) */
static void cursor_to(struct movie *movie, struct stream *stream,
                      uint32_t sample)
{
    struct mp4_track *media = &movie->mp4.tracks[stream->track];
    struct mp4_cursor *cursor = &stream->mp4;
    const int fd = stream->fd;

    rb->memset(cursor, 0, sizeof(*cursor));
    stream->left = 0;
    find_chunk(fd, media, cursor, sample);
    cursor->stts_left = entry(fd, &media->t[MP4_STTS], 0, 0);
    cursor->ctts_left = entry(fd, &media->t[MP4_CTTS], 0, 0);
    run_times(fd, media, cursor, cursor->sample);

    /* on through the chunk */
    if (!media->chunk_samples && cursor->sample < sample)
    {
        if (media->const_size)
            advance(fd, media, cursor, sample - cursor->sample,
                    (sample - cursor->sample) * media->const_size);
        while (cursor->sample < sample)
            advance(fd, media, cursor, 1,
                    entry(fd, &media->t[MP4_STSZ], cursor->sample, 0));
    }
    cursor->stss = count_keys(fd, &media->t[MP4_STSS], cursor->sample, true);
}

/* The last sample that starts by ms */
static uint32_t sample_at(struct movie *movie, const struct stream *stream,
                          uint32_t ms)
{
    struct mp4_track *media = &movie->mp4.tracks[stream->track];
    struct mp4_table *stts = &media->t[MP4_STTS];
    const uint64_t target = to_media(media, ms);
    uint64_t dts = 0;
    uint32_t sample = 0;

    for (uint32_t i = 0; i < stts->count; i++)
    {
        const uint32_t count = entry(stream->fd, stts, i, 0);
        const uint32_t duration = entry(stream->fd, stts, i, 1);
        if (duration && dts + (uint64_t)count * duration > target)
            return MIN(sample + (uint32_t)((target - dts) / duration),
                       media->samples - 1);
        dts += (uint64_t)count * duration;
        sample += count;
    }
    return media->samples ? media->samples - 1 : 0;
}

/* The last sync sample at or before sample, else the first */
static uint32_t key_before(int fd, struct mp4_track *media, uint32_t sample)
{
    struct mp4_table *stss = &media->t[MP4_STSS];

    if (!stss->count)
        return sample;
    const uint32_t keys = count_keys(fd, stss, sample, false);
    return entry(fd, stss, keys ? keys - 1 : 0, 0) - 1;
}

/* ---- headers ---- */

/* An MPEG-4 descriptor at *pos: its tag (-1 if none); *pos to its data */
static int descriptor(uint32_t *pos, uint32_t end, uint32_t *len)
{
    uint32_t avail = *pos < end ? MIN(end - *pos, 5u) : 0;
    const uint8_t *data = avail >= 2 ? peek(*pos, avail) : NULL;
    uint32_t i = 1, length = 0;

    if (!data)
        return -1;
    do
        length = (length << 7) | (data[i] & 0x7f);
    while ((data[i++] & 0x80) && i < avail);
    *pos += i;
    *len = MIN(length, end - *pos);
    return data[0];
}

/* An esds box: the object type, and where the decoder's setup is */
static int parse_esds(const struct box *box, uint32_t *setup,
                      uint32_t *setup_len)
{
    uint32_t pos = box->data + 4, len;    /* after the version and flags */

    if (descriptor(&pos, box->end, &len) != 3)    /* ES_Descriptor */
        return 0;
    uint8_t flags = u8(pos + 2);
    pos += 3;
    if (flags & 0x80)
        pos += 2;
    if (flags & 0x40)
        pos += 1 + u8(pos);
    if (flags & 0x20)
        pos += 2;
    if (descriptor(&pos, box->end, &len) != 4)    /* DecoderConfigDescriptor */
        return 0;
    uint32_t end = pos + len;
    int object_type = u8(pos);
    pos += 13;
    if (descriptor(&pos, end, &len) == 5)       /* DecoderSpecificInfo */
    {
        *setup = pos;
        *setup_len = len;
    }
    return object_type;
}

static void fourcc_name(char *buf, uint32_t fourcc)
{
    int letters = 4;
    while (letters > 1 && (char)(fourcc >> (8 * (4 - letters))) == ' ')
        letters--;    /* trailing spaces */
    for (int i = 0; i < letters; i++)
    {
        char letter = fourcc >> (24 - 8 * i);
        buf[i] = (letter >= ' ' && letter <= '~') ? letter : '?';
    }
    buf[letters] = '\0';
}

static const struct { uint32_t fcc; const char *name; } other_codecs[] = {
    { BOX('a','v','c','1'), "H.264" }, { BOX('a','v','c','3'), "H.264" },
    { BOX('h','v','c','1'), "H.265" }, { BOX('h','e','v','1'), "H.265" },
    { BOX('a','v','0','1'), "AV1" }, { BOX('v','p','0','9'), "VP9" },
    { BOX('v','p','0','8'), "VP8" }, { BOX('m','j','p','b'), "MJPEG-B" },
    { BOX('a','c','-','3'), "AC-3" }, { BOX('e','c','-','3'), "E-AC-3" },
    { BOX('a','l','a','c'), "ALAC" }, { BOX('O','p','u','s'), "Opus" },
    { BOX('f','L','a','C'), "FLAC" }, { BOX('s','a','m','r'), "AMR" },
    { BOX('s','a','w','b'), "AMR-WB" }, { BOX('w','v','t','t'), "WebVTT" },
    { BOX('c','6','0','8'), "CEA-608" }, { BOX('s','t','p','p'), "TTML" },
};

/* MPEG-4 object types, by name */
static const char *object_name(int object_type)
{
    switch (object_type)
    {
    case 0x20:              return "MPEG-4";
    case 0x21:              return "H.264";
    case 0x40: case 0x66: case 0x67: case 0x68:
                            return "AAC";
    case 0x69: case 0x6b:   return "MP3";
    case 0xa5:              return "AC-3";
    case 0xa6:              return "E-AC-3";
    case 0xa9:              return "DTS";
    case 0xad:              return "Opus";
    case 0xdd:              return "Vorbis";
    default:                return NULL;
    }
}

static bool is_mpeg1(uint32_t fourcc)
{
    return fourcc == BOX('m','1','v',' ') || fourcc == BOX('m','1','v','1') ||
           fourcc == BOX('m','p','e','g') || fourcc == BOX('m','p','1','v');
}

static bool is_mpeg2(uint32_t fourcc)
{
    /* also HDV and XDCAM: 'hdv1'.., 'xdv1'.., 'xd51'.. */
    return fourcc == BOX('m','2','v','1') || fourcc == BOX('m','p','2','v') ||
           (fourcc >> 8) == BOX(0,'h','d','v') ||
           (fourcc >> 8) == BOX(0,'x','d','v') ||
           (fourcc >> 8) == BOX(0,'x','d','5');
}

/* MPEG audio: the layer of the first frame (1-3), 0 if none */
static int mpa_layer(struct mp4_track *media)
{
    uint32_t at = u32(media->t[MP4_STCO].pos + 4 * media->co64);
    const uint8_t *header = at ? peek(at, 2) : NULL;

    if (!header || header[0] != 0xff || (header[1] & 0xe0) != 0xe0)
        return 0;
    return 4 - ((header[1] >> 1) & 3);
}

/* A sample description, and what set_codec() takes from it */
struct description {
    const struct box *entry;
    const char *name;           /* the codec's, NULL if it is not known */
    uint32_t setup, setup_len;  /* where MPEG video's sequence header is */
};

/* The object type of an MPEG-4 track, from its esds box after kids_at */
static int object_type_in(struct description *description, uint32_t kids_at)
{
    const struct box *entry = description->entry;
    const struct box kids = { 0, entry->data + kids_at, entry->end };
    struct box esds;

    return child(&kids, BOX('e','s','d','s'), &esds) ?
           parse_esds(&esds, &description->setup, &description->setup_len) : 0;
}

static bool is_mjpeg(uint32_t fourcc)
{
    return fourcc == BOX('j','p','e','g') || fourcc == BOX('m','j','p','a') ||
           fourcc == BOX('A','V','D','J') || fourcc == BOX('d','m','b','1');
}

/* These return whether the track plays */
static bool set_video_codec(struct vformat *format,
                            struct description *description)
{
    const struct box *entry = description->entry;
    const uint32_t fourcc = entry->type;
    const int object_type = fourcc == BOX('m','p','4','v') ?
                            object_type_in(description, 78) : 0;

    format->width = u16(entry->data + 24);
    format->height = u16(entry->data + 26);
    if (is_mjpeg(fourcc) || object_type == 0x6c)
    {
        format->codec = VC_MJPEG;
        description->name = "MJPEG";
    }
    else if (is_mpeg1(fourcc) || object_type == 0x6a)
    {
        format->codec = VC_MPEG;
        description->name = "MPEG-1";
    }
    else if (is_mpeg2(fourcc) || (object_type >= 0x60 && object_type <= 0x65))
    {
        format->codec = VC_MPEG;
        description->name = "MPEG-2";
    }
    else
        description->name = object_name(object_type);
    if (format->codec != VC_MPEG)
        description->setup_len = 0;
    return format->codec != VC_NONE && format->width && format->height &&
           format->width <= 4096 && format->height <= 4096;
}

/* 16-bit or 8-bit samples, by the fourcc */
static bool is_pcm(uint32_t fourcc, int bits)
{
    return (fourcc == BOX('t','w','o','s') && bits == 16) ||
           fourcc == BOX('s','o','w','t') ||
           (fourcc == BOX('r','a','w',' ') && bits == 8);
}

static bool set_audio_codec(struct aformat *format, struct mp4_track *media,
                            struct description *description)
{
    static const uint8_t kids_at[3] = { 28, 44, 64 };
    const struct box *entry = description->entry;
    const uint32_t fourcc = entry->type;
    const int version = u16(entry->data + 8);
    const int object_type = fourcc == BOX('m','p','4','a') ?
                            object_type_in(description,
                                           kids_at[MIN(version, 2)]) : 0;

    description->setup_len = 0;         /* (an AAC track's) */
    format->channels = u16(entry->data + 16);
    format->bits = u16(entry->data + 18);
    format->rate = u32(entry->data + 24) >> 16;
    format->block_align = 1;
    format->samples_per_block = 1;
    if (version < 2 && is_pcm(fourcc, format->bits))
    {
        format->codec = AC_PCM;
        format->big_endian = fourcc == BOX('t','w','o','s');
        format->block_align = format->channels * format->bits / 8;
        description->name = "PCM";
    }
    else if (version < 2 && fourcc == BOX('i','m','a','4'))
    {
        format->codec = AC_IMA_QT;
        format->block_align = 34 * format->channels;
        format->samples_per_block = 64;
        description->name = "IMA4";
    }
    else if (object_type == 0x69 || object_type == 0x6b ||
             fourcc == BOX('.','m','p','3'))
    {
        const int layer = mpa_layer(media);
        if (layer == 1 || layer == 2)
            format->codec = AC_MPA;
        description->name = layer == 1 ? "MP1" : layer == 2 ? "MP2" : "MP3";
    }
    else
        description->name = object_name(object_type);

    /* old QuickTime sound: a sample is a sample frame (stts says so), read a
       chunk at a time */
    const struct mp4_table *stts = &media->t[MP4_STTS];
    if (stts->count == 1 && u32(stts->pos + 4) == 1)
    {
        media->chunk_samples = format->samples_per_block;
        media->chunk_bytes = format->block_align;
    }
    return format->codec != AC_NONE && format->channels >= 1 &&
           format->channels <= 2 && format->rate >= 1000 &&
           format->rate <= 192000 && format->block_align;
}

/* The track's codec from its first sample description */
static void set_codec(struct track *track, struct mp4_track *media,
                      struct description *description)
{
    const uint32_t fourcc = description->entry->type;

    fourcc_name(track->codec, fourcc);
    if (track->type == TRACK_VIDEO)
        track->supported = set_video_codec(&track->video, description);
    else if (track->type == TRACK_AUDIO)
        track->supported = set_audio_codec(&track->audio, media, description);
    else if (fourcc == BOX('t','x','3','g') || fourcc == BOX('t','e','x','t'))
    {
        track->text = SC_TX3G;
        description->name = fourcc == BOX('t','x','3','g') ? "TX3G" : "Text";
        track->supported = true;
    }

    const char *name = description->name;
    for (unsigned i = 0; !name && i < ARRAYLEN(other_codecs); i++)
        if (fourcc == other_codecs[i].fcc)
            name = other_codecs[i].name;
    if (name)
        rb->strlcpy(track->codec, name, sizeof(track->codec));
    if (!media->samples || !media->timescale || !media->t[MP4_STCO].count ||
        !media->t[MP4_STSC].count)
        track->supported = false;
}

static void parse_elst(struct mp4_track *media, const struct box *box,
                       uint32_t movie_scale)
{
    bool wide = u8(box->data) == 1;
    const uint32_t size = wide ? 20 : 12, count = u32(box->data + 4);
    uint32_t pos = box->data + 8;

    for (uint32_t i = 0; i < count && pos + size <= box->end; i++, pos += size)
    {
        const uint64_t duration = wide ? u64(pos) : u32(pos);
        int32_t time = wide ? (int32_t)u32(pos + 12) : (int32_t)u32(pos + 4);
        if (wide && u32(pos + 8) == 0xffffffff)
            time = -1;
        if (time == -1)     /* empty: nothing shows for a while */
        {
            media->delay_ms += duration * 1000 / movie_scale;
            continue;
        }
        media->start = time > 0 ? time : 0;
        break;
    }
}

/* The ids of the tracks that hold chapters */
struct chapter_tracks {
    uint32_t ids[MAX_CHAP_REFS];
    int count;
};

/* The track's own boxes: its id, the chapters' tracks, its edit list */
static void parse_track_header(struct track *track, struct mp4_track *media,
                               const struct box *trak, uint32_t movie_scale,
                               struct chapter_tracks *chapters)
{
    struct box box, inner;

    FOR_BOXES(trak, box)
    {
        if (box.type == BOX('t','k','h','d'))
        {
            track->is_default = u32(box.data) & 1;      /* enabled */
            track->id = u32(box.data + (u8(box.data) == 1 ? 20 : 12));
        }
        else if (box.type == BOX('t','r','e','f'))
        {
            FOR_BOXES(&box, inner)
            {
                if (inner.type != BOX('c','h','a','p'))
                    continue;
                for (uint32_t pos = inner.data; pos + 4 <= inner.end &&
                     chapters->count < MAX_CHAP_REFS; pos += 4)
                    chapters->ids[chapters->count++] = u32(pos);
            }
        }
        else if (box.type == BOX('e','d','t','s') &&
                 child(&box, BOX('e','l','s','t'), &inner))
            parse_elst(media, &inner, movie_scale);
    }
}

/* Its time scale and language. Returns its handler: what kind it is. */
static uint32_t parse_media_header(struct track *track,
                                   struct mp4_track *media,
                                   const struct box *mdia)
{
    struct box box;
    uint32_t handler = 0;

    FOR_BOXES(mdia, box)
    {
        if (box.type == BOX('h','d','l','r'))
            handler = u32(box.data + 8);
        if (box.type != BOX('m','d','h','d'))
            continue;
        const bool wide = u8(box.data) == 1;
        const uint16_t lang = u16(box.data + (wide ? 32 : 20));
        media->timescale = u32(box.data + (wide ? 20 : 12));
        if (lang >= 0x400)      /* ISO 639-2, else a Macintosh code */
        {
            for (int i = 0; i < 3; i++)
                track->lang[i] = ((lang >> (10 - 5 * i)) & 31) + 0x60;
            if (!rb->strcmp(track->lang, "und"))
                track->lang[0] = '\0';
        }
    }
    return handler;
}

/* Returns false for timecodes, hints and such */
static bool set_type(struct track *track, uint32_t handler)
{
    switch (handler)
    {
    case BOX('v','i','d','e'):
        track->type = TRACK_VIDEO;
        return true;
    case BOX('s','o','u','n'):
        track->type = TRACK_AUDIO;
        return true;
    case BOX('t','e','x','t'):
    case BOX('s','b','t','l'):
    case BOX('s','u','b','t'):
        track->type = TRACK_TEXT;
        return true;
    default:
        return false;
    }
}

/* Where the sample tables are; the sample descriptions' box to *stsd */
static void parse_tables(struct mp4_track *media, const struct box *stbl,
                         struct box *stsd)
{
    static const struct { uint32_t type; uint8_t table, size; } tables[] = {
        { BOX('s','t','t','s'), MP4_STTS, 8 },
        { BOX('c','t','t','s'), MP4_CTTS, 8 },
        { BOX('s','t','s','s'), MP4_STSS, 4 },
        { BOX('s','t','s','c'), MP4_STSC, 12 },
        { BOX('s','t','s','z'), MP4_STSZ, 4 },
        { BOX('s','t','c','o'), MP4_STCO, 4 },
        { BOX('c','o','6','4'), MP4_STCO, 8 },
    };
    struct box box;

    FOR_BOXES(stbl, box)
    {
        uint32_t head = 8;      /* version, flags, count */
        if (box.type == BOX('s','t','s','d'))
            *stsd = box;
        if (box.type == BOX('s','t','s','z'))
        {
            media->const_size = u32(box.data + 4);
            media->samples = u32(box.data + 8);
            if (media->const_size)
                continue;
            head = 12;
        }
        for (unsigned i = 0; i < ARRAYLEN(tables); i++)
        {
            if (box.type != tables[i].type)
                continue;
            struct mp4_table *table = &media->t[tables[i].table];
            table->size = tables[i].size;
            table->pos = box.data + head;
            table->count = table->pos <= box.end ?
                           MIN(u32(table->pos - 4),
                               (box.end - table->pos) / table->size) : 0;
            media->co64 |= box.type == BOX('c','o','6','4');
        }
    }
}

/* The track last read is the one to show */
static void take_video(struct movie *movie, const struct mp4_track *media,
                       const struct description *description)
{
    const uint32_t len = MIN(description->setup_len, VEXTRA_MAX);
    const uint8_t *setup = len ? peek(description->setup, len) : NULL;

    movie->video = movie->ntracks;
    movie->vextra_len = setup ? len : 0;
    if (setup)
        rb->memcpy(movie->vextra, setup, len);
    if (media->timescale && media->t[MP4_STTS].count)
        movie->frame_us = (uint64_t)u32(media->t[MP4_STTS].pos + 4) *
                          1000000 / media->timescale;
}

static void parse_trak(struct movie *movie, const struct box *trak,
                       uint32_t movie_scale, struct chapter_tracks *chapters)
{
    struct track *track = &movie->tracks[movie->ntracks];
    struct mp4_track *media = &movie->mp4.tracks[movie->ntracks];
    struct box mdia, minf, stbl, stsd = { 0, 0, 0 }, entry;
    struct description description = { .entry = &entry };

    rb->memset(track, 0, sizeof(*track));
    rb->memset(media, 0, sizeof(*media));
    if (!child(trak, BOX('m','d','i','a'), &mdia) ||
        !child(&mdia, BOX('m','i','n','f'), &minf) ||
        !child(&minf, BOX('s','t','b','l'), &stbl))
        return;
    parse_track_header(track, media, trak, movie_scale, chapters);
    if (!set_type(track, parse_media_header(track, media, &mdia)))
        return;
    parse_tables(media, &stbl, &stsd);
    if (stsd.type && box_at(stsd.data + 8, stsd.end, &entry))
        set_codec(track, media, &description);
    if (track->type == TRACK_VIDEO && (movie->video < 0 ||
        (track->supported && !movie->tracks[movie->video].supported)))
        take_video(movie, media, &description);
    movie->ntracks++;
}

static void parse_udta(struct movie *movie, const struct box *udta)
{
    struct box box, list, name, data;

    FOR_BOXES(udta, box)
    {
        if (box.type == BOX(0xa9,'n','a','m') && box.end - box.data > 4)
        {
            /* QuickTime's: a length, a language, the text */
            read_string(movie->title, sizeof(movie->title), box.data + 4,
                        MIN(u16(box.data), box.end - box.data - 4));
        }
        else if (box.type == BOX('m','e','t','a'))
        {
            struct box meta = box;
            if (!u32(meta.data))
                meta.data += 4;     /* ISO's version and flags */
            if (child(&meta, BOX('i','l','s','t'), &list) &&
                child(&list, BOX(0xa9,'n','a','m'), &name) &&
                child(&name, BOX('d','a','t','a'), &data) &&
                data.end - data.data > 8)
                read_string(movie->title, sizeof(movie->title), data.data + 8,
                            data.end - data.data - 8);
        }
    }
}

/* A chapter track's samples start the chapters; it goes from the list */
static void take_chapters(struct movie *movie, int index)
{
    struct mp4_track *media = &movie->mp4.tracks[index];
    struct mp4_table stts = media->t[MP4_STTS];
    uint8_t one[8];
    uint64_t dts = 0;

    stts.buf = one;
    stts.cap = 1;
    stts.n = 0;
    for (uint32_t run = 0; media->timescale && run < stts.count &&
         movie->nchapters < MAX_CHAPTERS; run++)
    {
        const uint32_t count = entry(rd_fd, &stts, run, 0);
        const uint32_t duration = entry(rd_fd, &stts, run, 1);
        for (uint32_t i = 0; i < count && movie->nchapters < MAX_CHAPTERS;
             i++, dts += duration)
            movie->chapters[movie->nchapters++] = to_ms(media, dts);
    }
    movie->ntracks--;
    rb->memmove(&movie->tracks[index], &movie->tracks[index + 1],
                (movie->ntracks - index) * sizeof(movie->tracks[0]));
    rb->memmove(&movie->mp4.tracks[index], &movie->mp4.tracks[index + 1],
                (movie->ntracks - index) * sizeof(movie->mp4.tracks[0]));
    if (movie->video > index)
        movie->video--;
}

static bool holds_chapters(const struct track *track,
                           const struct chapter_tracks *chapters)
{
    for (int i = 0; i < chapters->count; i++)
        if (track->type == TRACK_TEXT && track->id == (int)chapters->ids[i] &&
            track->id)
            return true;
    return false;
}

/* The movie's header. Returns its time scale. */
static uint32_t parse_mvhd(struct movie *movie, const struct box *moov)
{
    struct box box;

    if (!child(moov, BOX('m','v','h','d'), &box))
        return 1000;
    const bool wide = u8(box.data) == 1;
    const uint32_t scale = MAX(u32(box.data + (wide ? 20 : 12)), 1u);
    const uint64_t duration = wide ? u64(box.data + 24) : u32(box.data + 16);
    movie->duration = duration * 1000 / scale;
    return scale;
}

static void parse_moov(struct movie *movie, const struct box *moov)
{
    const uint32_t scale = parse_mvhd(movie, moov);
    struct chapter_tracks chapters = { .count = 0 };
    struct box box;

    FOR_BOXES(moov, box)
    {
        if (box.type == BOX('t','r','a','k') && movie->ntracks < MAX_TRACKS)
            parse_trak(movie, &box, scale, &chapters);
        else if (box.type == BOX('u','d','t','a'))
            parse_udta(movie, &box);
    }
    for (int i = movie->ntracks - 1; i >= 0; i--)
        if (holds_chapters(&movie->tracks[i], &chapters))
            take_chapters(movie, i);
}

/* Windows on the tables of the tracks that can play */
static bool allocate_windows(struct movie *movie)
{
    for (int i = 0; i < movie->ntracks; i++)
    {
        for (int k = 0; movie->tracks[i].supported && k < MP4_TABLES; k++)
        {
            struct mp4_table *table = &movie->mp4.tracks[i].t[k];
            if (!table->count)
                continue;
            table->cap = MIN(table->count, TABLE_WINDOW / table->size);
            table->buf = player_alloc(table->cap * table->size);
            if (!table->buf)
                return false;
        }
    }
    return true;
}

static int mp4_open(struct movie *movie, int fd)
{
    struct box box, moov = { 0, 0, 0 };

    rd_fd = fd;
    movie->format = "QuickTime";
    for (uint32_t pos = 0; box_at(pos, movie->file_size, &box); pos = box.end)
    {
        if (box.type == BOX('f','t','y','p') &&
            u32(box.data) != BOX('q','t',' ',' '))
            movie->format = "MP4";
        else if (box.type == BOX('m','o','o','v'))
            moov = box;
    }
    if (!moov.type)
        return DEMUX_ERR_FORMAT;    /* or its index is compressed ('cmov') */

    movie->video = -1;
    parse_moov(movie, &moov);
    if (movie->video < 0)
        return DEMUX_ERR_NO_VIDEO;
    if (!movie->tracks[movie->video].supported)
        return DEMUX_ERR_VCODEC;
    if (!allocate_windows(movie))
        return DEMUX_ERR_MEMORY;
    movie->pts = true;
    return DEMUX_OK;
}

static void mp4_stream_init(struct movie *movie, struct stream *stream)
{
    cursor_to(movie, stream, 0);
}

/* ---- packets ---- */

static bool mp4_next(struct movie *movie, struct stream *stream,
                     struct packet *packet)
{
    struct mp4_track *media = &movie->mp4.tracks[stream->track];
    struct mp4_cursor *cursor = &stream->mp4;
    int fd = stream->fd;

    stream->left = 0;
    for (;;)
    {
        if (cursor->sample >= media->samples)
            return false;
        if (cursor->chunk_left)
            break;
        if (++cursor->chunk >= media->t[MP4_STCO].count)
            return false;
        enter_chunk(fd, media, cursor);
    }
    if (stream->limit && cursor->offset >= stream->limit)
        return false;

    uint32_t samples = 1, bytes;
    if (media->chunk_samples)
    {
        samples = MIN(cursor->chunk_left, media->samples - cursor->sample);
        bytes = samples / media->chunk_samples * media->chunk_bytes;
    }
    else
        bytes = media->const_size ? media->const_size :
                entry(fd, &media->t[MP4_STSZ], cursor->sample, 0);
    int64_t pts = cursor->dts;
    if (media->t[MP4_CTTS].count)
        pts += (int32_t)entry(fd, &media->t[MP4_CTTS], cursor->ctts, 1);
    packet->ms = to_ms(media, pts > 0 ? pts : 0);
    packet->dur_ms = (uint64_t)samples *
                     entry(fd, &media->t[MP4_STTS], cursor->stts, 1) * 1000 /
                     media->timescale;
    packet->key = media->chunk_samples || is_key(fd, media, cursor);
    packet->size = stream->left = bytes;
    uint32_t at = cursor->offset;
    advance(fd, media, cursor, samples, bytes);
    rb->lseek(fd, at, SEEK_SET);
    return true;
}

/* ---- seeking ---- */

static bool mp4_seek(struct movie *movie, struct stream *video,
                     struct stream *audio, struct stream *text, uint32_t ms,
                     uint32_t *at)
{
    *at = ms;
    if (video)
    {
        struct mp4_track *media = &movie->mp4.tracks[video->track];
        uint32_t key = key_before(video->fd, media,
                                  sample_at(movie, video, ms));
        /* found by decoding time: one that shows after ms (ctts) goes
           back a keyframe */
        for (int tries = 0; tries < 2; tries++)
        {
            struct stream ahead;
            struct packet packet;
            cursor_to(movie, video, key);
            ahead = *video;
            if (!mp4_next(movie, &ahead, &packet))
                break;
            *at = packet.ms;
            uint32_t before = key ? key_before(video->fd, media, key - 1) : key;
            if (packet.ms <= ms || before >= key)
                break;
            key = before;
        }
    }
    if (audio)
        cursor_to(movie, audio, sample_at(movie, audio, ms));
    if (text)
        cursor_to(movie, text, sample_at(movie, text, ms));
    return true;
}

static uint32_t mp4_tell(const struct stream *stream)
{
    return stream->mp4.offset;
}

const struct demux_ops mp4_ops = {
    .open = mp4_open,
    .stream_init = mp4_stream_init,
    .next = mp4_next,
    .seek = mp4_seek,
    .tell = mp4_tell,
};
