/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * AVI (RIFF, with OpenDML's 'AVIX' continuation and the idx1 index).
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

#define FCC(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 8) | \
                         ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))
#define TWOCC(a, b)     ((uint16_t)((a) | ((b) << 8)))
#define ALIGN2(x)       (((x) + 1) & ~1u)
#define AVIIF_KEYFRAME  0x10

#define rd32 demux_rd32le

/* A list of this type? header: its first 12 bytes */
static inline bool is_list(const uint8_t *header, uint32_t type)
{
    return rd32(header) == FCC('L','I','S','T') && rd32(header + 8) == type;
}

/* What an index scan has counted up to an entry */
struct index_count {
    uint32_t pictures;
    uint32_t audio_chunks, audio_bytes;
    uint32_t key_frame, key_offset;     /* the last keyframe before */
};

/* The counts at every CHECK_STEP-th idx1 entry, made while seeks scan the
 * index, so that later seeks start close by. They count the audio track of
 * the last seek. */
#define CHECK_STEP  2048
#define CHECKS_MAX  256
static struct index_count *checks;      /* in the player's memory */
static uint32_t check_count, check_room;
static uint16_t checks_audio_id;

/* idx1 entries read at a time */
#define ENTRY_SIZE  16
#define ENTRIES     32

/* Chunk padding: none (a list's own end), to an even size as RIFF says,
 * or to 4 bytes (the movi chunks of a player maker's converter) */
#define PAD_NONE    0
#define PAD_EVEN    1
#define PAD_QUAD    3

/* Where the chunk at pos with this size ends (its size padded by pad, a
 * PAD_* mask), no further than limit: no size makes a walk stand still,
 * go back or leave its list */
static inline uint32_t chunk_end(uint32_t pos, uint32_t size, uint32_t pad,
                                 uint32_t limit)
{
    uint64_t end = (uint64_t)pos + 8 +
                   (((uint64_t)size + pad) & ~(uint64_t)pad);
    return end < limit ? (uint32_t)end : limit;
}

static void parse_strl(struct movie *movie, int fd, uint32_t pos, uint32_t end,
                       int number)
{
    uint8_t strh[56], strf[64], header[8];
    uint32_t strf_size = 0;
    bool have_strh = false;

    rb->memset(strh, 0, sizeof(strh));
    rb->memset(strf, 0, sizeof(strf));
    while (pos + 8 <= end && demux_read_at(fd, pos, header, 8))
    {
        uint32_t id = rd32(header), size = rd32(header + 4);
        if (id == FCC('s','t','r','h'))
            have_strh = demux_read_at(fd, pos + 8, strh,
                                      MIN(size, sizeof(strh)));
        else if (id == FCC('s','t','r','f') &&
                 demux_read_at(fd, pos + 8, strf, MIN(size, sizeof(strf))))
            strf_size = MIN(size, sizeof(strf));
        pos = chunk_end(pos, size, PAD_EVEN, end);
    }
    uint32_t type = rd32(strh);
    if (!have_strh || strf_size == 0 || movie->ntracks == MAX_TRACKS ||
        (type != FCC('v','i','d','s') && type != FCC('a','u','d','s')))
        return;

    struct track *track = &movie->tracks[movie->ntracks];
    rb->memset(track, 0, sizeof(*track));
    track->id = number;
    if (type == FCC('v','i','d','s'))
    {
        demux_parse_bitmap(track, strf, strf_size, rd32(strh + 4));
        if (movie->video >= 0 && movie->tracks[movie->video].supported)
            return;     /* only the first video track plays */
        movie->video = movie->ntracks;
        movie->avi.frame_scale = rd32(strh + 20);
        movie->avi.frame_rate = rd32(strh + 24);
        movie->duration = rd32(strh + 32);    /* frames, for now */
    }
    else
    {
        demux_parse_wave(track, strf, strf_size);
        movie->avi.audio[movie->ntracks].scale = rd32(strh + 20);
        movie->avi.audio[movie->ntracks].rate = rd32(strh + 24);
        movie->avi.audio[movie->ntracks].sample_size = rd32(strh + 44);
        movie->avi.audio[movie->ntracks].avg_bytes = rd32(strf + 8);
    }
    movie->ntracks++;
}

/* avih: the frame rate, if the stream header has none, and a frame count */
static void parse_hdrl(struct movie *movie, int fd, uint32_t pos, uint32_t end,
                       uint8_t *avih)
{
    uint8_t header[12];
    int streams = 0;

    while (pos + 8 <= end && demux_read_at(fd, pos, header, 12))
    {
        uint32_t id = rd32(header), size = rd32(header + 4);
        if (id == FCC('a','v','i','h'))
            demux_read_at(fd, pos + 8, avih, MIN(size, 20));
        else if (is_list(header, FCC('s','t','r','l')))
            parse_strl(movie, fd, pos + 12,
                       chunk_end(pos, size, PAD_NONE, end), streams++);
        pos = chunk_end(pos, size, PAD_EVEN, end);
    }
}

/* Find what idx1 offsets are relative to: the 'movi' fourcc (as the
 * specification says) or the start of the file (some writers). */
static void check_index(struct avi_info *avi, int fd)
{
    uint8_t entry[16], id[4];

    if (avi->idx1_count > 0 && demux_read_at(fd, avi->idx1_pos, entry, 16))
    {
        const uint32_t bases[] = { avi->movi_start - 4, 0 };
        for (unsigned i = 0; i < ARRAYLEN(bases); i++)
        {
            if (demux_read_at(fd, bases[i] + rd32(entry + 8), id, 4) &&
                rd32(id) == rd32(entry))
            {
                avi->idx1_base = bases[i];
                return;
            }
        }
    }
    avi->idx1_pos = 0;
    avi->idx1_count = 0;
}

static bool fourcc_at(int fd, uint32_t pos)
{
    uint8_t id[4];
    if (!demux_read_at(fd, pos, id, 4))
        return false;
    for (int i = 0; i < 4; i++)
        if (id[i] < 0x20 || id[i] > 0x7e)
            return false;
    return true;
}

/* How the movi chunks are padded: to 4 bytes if only that finds a chunk
 * after the first one */
static uint32_t movi_pad(const struct avi_info *avi, int fd)
{
    uint8_t header[8];
    if (!demux_read_at(fd, avi->movi_start, header, 8))
        return PAD_EVEN;
    const uint32_t size = rd32(header + 4);
    uint32_t even = chunk_end(avi->movi_start, size, PAD_EVEN, avi->movi_end);
    uint32_t quad = chunk_end(avi->movi_start, size, PAD_QUAD, avi->movi_end);
    if (even != quad && quad + 8 <= avi->movi_end && !fourcc_at(fd, even) &&
        fourcc_at(fd, quad))
        return PAD_QUAD;
    return PAD_EVEN;
}

static uint32_t frame_ms(const struct avi_info *avi, uint32_t frame)
{
    return (uint64_t)frame * avi->frame_scale * 1000 / avi->frame_rate;
}

/* The first RIFF's lists: the headers, the data, the index */
static void parse_riff(struct movie *movie, int fd, uint8_t *avih)
{
    struct avi_info *avi = &movie->avi;
    uint8_t header[12];
    uint32_t pos = 12;
    while (pos + 8 <= avi->riff_end && demux_read_at(fd, pos, header, 12))
    {
        uint32_t id = rd32(header), size = rd32(header + 4);
        uint32_t end = chunk_end(pos, size, PAD_NONE, avi->riff_end);
        if (is_list(header, FCC('h','d','r','l')))
            parse_hdrl(movie, fd, pos + 12, end, avih);
        else if (is_list(header, FCC('m','o','v','i')) && !avi->movi_start)
        {
            avi->movi_start = pos + 12;
            avi->movi_end = size ? end : avi->riff_end;
            pos = ALIGN2(avi->movi_end);
            continue;
        }
        else if (id == FCC('i','d','x','1') && avi->movi_start)
        {
            avi->idx1_pos = pos + 8;
            avi->idx1_count = (end - pos - 8) / 16;
        }
        pos = chunk_end(pos, size, PAD_EVEN, avi->riff_end);
    }
}

static int avi_open(struct movie *movie, int fd)
{
    struct avi_info *avi = &movie->avi;
    uint8_t header[12], avih[20];

    rb->memset(avih, 0, sizeof(avih));
    check_count = check_room = 0;

    demux_read_at(fd, 0, header, 12);
    /* a file still being written has a zero or short RIFF size */
    avi->riff_end = rd32(header + 4) + 8;
    if (avi->riff_end <= 12 || avi->riff_end > movie->file_size)
        avi->riff_end = movie->file_size;
    parse_riff(movie, fd, avih);

    if (avi->movi_start == 0)
        return DEMUX_ERR_FORMAT;
    if (movie->video < 0)
        return DEMUX_ERR_NO_VIDEO;
    if (!movie->tracks[movie->video].supported)
        return DEMUX_ERR_VCODEC;

    if (avi->frame_scale == 0 || avi->frame_rate == 0)
    {
        avi->frame_scale = rd32(avih) ? rd32(avih) : 40000;  /* us per frame */
        avi->frame_rate = 1000000;
    }
    movie->format = "AVI";
    /* the larger count: OpenDML's avih counts the first RIFF only, and the
     * converter that pads to 4 bytes leaves the stream's at 2 */
    movie->duration = frame_ms(avi, MAX(movie->duration, rd32(avih + 16)));
    avi->chunk_pad = movi_pad(avi, fd);
    movie->frame_us = (uint64_t)avi->frame_scale * 1000000 / avi->frame_rate;
    check_index(avi, fd);
    if (avi->idx1_count)
    {
        /* without memory for them, seeks scan from the start */
        check_room = MIN(avi->idx1_count / CHECK_STEP + 1, CHECKS_MAX);
        checks = player_alloc(check_room * sizeof(*checks));
        if (!checks)
            check_room = 0;
    }
    return DEMUX_OK;
}

static void avi_stream_init(struct movie *movie, struct stream *stream)
{
    struct avi_cursor *cursor = &stream->avi;
    int number = movie->tracks[stream->track].id;

    rb->memset(cursor, 0, sizeof(*cursor));
    cursor->id = TWOCC('0' + number / 10, '0' + number % 10);
    cursor->pos = cursor->cur = movie->avi.movi_start;
    cursor->end = movie->avi.movi_end;
    cursor->riff_end = movie->avi.riff_end;
}

static void cursor_set_eof(const struct movie *movie, struct stream *stream)
{
    stream->avi.pos = stream->avi.end = stream->avi.riff_end = movie->file_size;
    stream->left = 0;
}

/* OpenDML: the data goes on in the 'movi' list of a following RIFF 'AVIX' */
static bool next_movi(const struct movie *movie, struct stream *stream)
{
    struct avi_cursor *cursor = &stream->avi;
    uint8_t header[12];
    uint32_t pos = ALIGN2(cursor->riff_end);

    if (pos + 12 > movie->file_size ||
        !demux_read_at(stream->fd, pos, header, 12) ||
        rd32(header) != FCC('R','I','F','F') ||
        rd32(header + 8) != FCC('A','V','I','X'))
        return false;
    const uint32_t riff_end = chunk_end(pos, rd32(header + 4), PAD_NONE,
                                        movie->file_size);
    for (pos += 12;
         pos + 12 <= riff_end && demux_read_at(stream->fd, pos, header, 12);
         pos = chunk_end(pos, rd32(header + 4), PAD_EVEN, riff_end))
    {
        if (is_list(header, FCC('m','o','v','i')))
        {
            cursor->pos = pos + 12;
            cursor->end = chunk_end(pos, rd32(header + 4), PAD_NONE, riff_end);
            cursor->riff_end = riff_end;
            return true;
        }
    }
    return false;
}

static inline bool is_data_chunk(uint32_t id)
{
    uint16_t type = id >> 16;
    return type == TWOCC('d','c') || type == TWOCC('d','b') ||
           type == TWOCC('w','b');
}

/* The time of an audio stream position */
static uint32_t audio_ms(const struct movie *movie, int track, uint32_t count,
                         uint32_t bytes)
{
    const struct aformat *format = &movie->tracks[track].audio;
    const struct avi_audio_header *header = &movie->avi.audio[track];

    if (format->codec != AC_MPA)     /* fixed-size blocks: the format says */
        return (uint64_t)(bytes / format->block_align) *
               format->samples_per_block * 1000 / format->rate;
    if (header->sample_size == 0 && header->scale && header->rate)
        /* a chunk a frame */
        return (uint64_t)count * header->scale * 1000 / header->rate;
    return header->avg_bytes ? (uint64_t)bytes * 1000 / header->avg_bytes : 0;
}

/* A place in the audio: the byte or, where each chunk is a frame, the chunk */
struct audio_place {
    bool by_chunk;
    uint32_t number;
};

static struct audio_place audio_at(const struct movie *movie, int track,
                                   uint32_t ms)
{
    const struct aformat *format = &movie->tracks[track].audio;
    const struct avi_audio_header *header = &movie->avi.audio[track];

    if (format->codec != AC_MPA)
        return (struct audio_place){ false, (uint64_t)ms * format->rate / 1000 /
                                            format->samples_per_block *
                                            format->block_align };
    if (header->sample_size == 0 && header->scale && header->rate)
        return (struct audio_place){ true, (uint64_t)ms * header->rate /
                                           ((uint64_t)header->scale * 1000) };
    return (struct audio_place){ false,
                                 (uint64_t)ms * header->avg_bytes / 1000 };
}

/* Is it in (or before) the chunk after this many chunks and bytes? */
static bool is_in_chunk(struct audio_place place, uint32_t chunks,
                        uint32_t bytes, uint32_t size)
{
    return place.by_chunk ? chunks >= place.number
                          : place.number < bytes + size;
}

/* The time of the chunk that comes next in the stream */
static void describe_packet(const struct movie *movie,
                            const struct stream *stream, struct packet *packet)
{
    const struct avi_cursor *cursor = &stream->avi;

    packet->dur_ms = 0;
    if (stream->track == movie->video)
    {
        packet->ms = frame_ms(&movie->avi, cursor->count);
        packet->key = movie->tracks[movie->video].video.codec != VC_MPEG;
    }
    else
    {
        packet->ms = audio_ms(movie, stream->track, cursor->count,
                              cursor->bytes);
        packet->key = true;
    }
}

static bool avi_next(struct movie *movie, struct stream *stream,
                     struct packet *packet)
{
    struct avi_cursor *cursor = &stream->avi;
    uint8_t header[12];

    cursor->bytes += cursor->size;
    cursor->size = stream->left = 0;
    for (;;)
    {
        if (cursor->pos + 8 > cursor->end)
        {
            if (!next_movi(movie, stream))
            {
                cursor_set_eof(movie, stream);
                return false;
            }
            continue;
        }
        if (!demux_read_at(stream->fd, cursor->pos, header, 8))
        {
            cursor_set_eof(movie, stream);
            return false;
        }
        uint32_t id = rd32(header), size = rd32(header + 4);
        uint32_t data = cursor->pos + 8;
        if (id == FCC('L','I','S','T'))
        {
            /* chunks grouped in 'rec ' lists: step inside */
            if (demux_read_at(stream->fd, data, header + 8, 4) &&
                rd32(header + 8) == FCC('r','e','c',' '))
                cursor->pos = data + 4;
            else
                cursor->pos = chunk_end(cursor->pos, size,
                                        movie->avi.chunk_pad, cursor->end);
            continue;
        }
        cursor->cur = cursor->pos;
        cursor->pos = chunk_end(cursor->cur, size, movie->avi.chunk_pad,
                                cursor->end);
        if ((id & 0xffff) != cursor->id || !is_data_chunk(id))
            continue;   /* other streams, 'ix##', JUNK */
        if (size > movie->file_size - data)     /* truncated file */
            size = movie->file_size - data;
        if (rb->lseek(stream->fd, data, SEEK_SET) != (off_t)data)
        {
            cursor_set_eof(movie, stream);
            return false;
        }
        packet->size = cursor->size = stream->left = size;
        describe_packet(movie, stream, packet);
        cursor->count++;
        return true;
    }
}

/* Make the current chunk the next one avi_next() returns */
static void cursor_unread(struct stream *stream)
{
    stream->avi.pos = stream->avi.cur;
    stream->avi.count--;
    stream->avi.size = stream->left = 0;
}

static void cursor_set(const struct movie *movie, struct stream *stream,
                       uint32_t header, uint32_t count, uint32_t bytes)
{
    struct avi_cursor *cursor = &stream->avi;
    cursor->pos = cursor->cur = header;
    cursor->end = movie->avi.movi_end;
    cursor->riff_end = movie->avi.riff_end;
    cursor->count = count;
    cursor->bytes = bytes;
    cursor->size = stream->left = 0;
}

/* Without an index (or past it): walk the chunks */
static bool walk_video(struct movie *movie, struct stream *video,
                       uint32_t frame)
{
    struct packet packet;

    if (frame < video->avi.count)
        avi_stream_init(movie, video);
    while (video->avi.count < frame)
        if (!avi_next(movie, video, &packet))
            return false;
    return true;
}

static void walk_audio(struct movie *movie, struct stream *audio,
                       struct audio_place place)
{
    const struct avi_cursor *cursor = &audio->avi;
    struct packet packet;

    if (place.number < (place.by_chunk ? cursor->count
                                       : cursor->bytes + cursor->size))
        avi_stream_init(movie, audio);
    while (avi_next(movie, audio, &packet))
    {
        if (is_in_chunk(place, cursor->count - 1, cursor->bytes, packet.size))
        {
            cursor_unread(audio);
            return;
        }
    }
    /* the audio ends first: stays at the end */
}

/* ---- seeking by the index ---- */

struct index_search {
    /* wanted: this picture's keyframe, the audio chunk with this place */
    uint32_t frame;
    struct audio_place place;
    uint16_t video_id, audio_id;        /* audio_id 0: no audio */
    bool intra;                         /* every picture is a keyframe */
    /* found so far; .count's keyframe is the picture's */
    struct index_count count;
    bool frame_found, key_found, audio_found;
    uint32_t audio_offset;              /* the audio chunk, 0: not found */
    uint32_t audio_chunks, audio_bytes; /* and what comes before it */
};

/* Start at the last checkpoint before both. Returns its entry. */
static uint32_t start_at_check(struct index_search *search)
{
    if (search->audio_id != checks_audio_id)
    {
        check_count = 0;
        checks_audio_id = search->audio_id;
    }
    for (uint32_t i = check_count; i > 0; i--)
    {
        const struct index_count *check = &checks[i - 1];
        const uint32_t audio = search->place.by_chunk ? check->audio_chunks
                                                      : check->audio_bytes;
        if (check->pictures <= search->frame && audio <= search->place.number)
        {
            search->count = *check;
            search->key_found = check->key_offset != 0;
            return (i - 1) * CHECK_STEP;
        }
    }
    return 0;
}

static void scan_entry(struct index_search *search, const uint8_t *entry)
{
    struct index_count *count = &search->count;
    const uint32_t id = rd32(entry), offset = rd32(entry + 8);

    if (!is_data_chunk(id))
        return;
    if ((id & 0xffff) == search->video_id && !search->frame_found)
    {
        if (search->intra || (rd32(entry + 4) & AVIIF_KEYFRAME))
        {
            count->key_frame = count->pictures;
            count->key_offset = offset;
            search->key_found = true;
        }
        if (count->pictures++ == search->frame)
            search->frame_found = true;
    }
    else if ((id & 0xffff) == search->audio_id)
    {
        const uint32_t size = rd32(entry + 12);
        if (!search->audio_found &&
            is_in_chunk(search->place, count->audio_chunks,
                        count->audio_bytes, size))
        {
            search->audio_found = true;
            search->audio_offset = offset;
            search->audio_chunks = count->audio_chunks;
            search->audio_bytes = count->audio_bytes;
        }
        count->audio_chunks++;
        count->audio_bytes += size;
    }
}

/* Scan idx1 for the last keyframe at or before frame (any frame, for
 * intra-only video) and the audio at ms. Returns false if the frame isn't in
 * the index. */
static bool search_index(const struct movie *movie, const struct stream *video,
                         const struct stream *audio, uint32_t frame,
                         uint32_t ms, struct index_search *search)
{
    const struct avi_info *avi = &movie->avi;
    uint8_t entries[ENTRIES * ENTRY_SIZE];

    rb->memset(search, 0, sizeof(*search));
    search->frame = frame;
    search->video_id = video->avi.id;
    search->intra = movie->tracks[movie->video].video.codec != VC_MPEG;
    if (audio)
    {
        search->audio_id = audio->avi.id;
        search->place = audio_at(movie, audio->track, ms);
    }
    else
        search->audio_found = true;

    uint32_t entry = start_at_check(search);
    while (entry < avi->idx1_count)
    {
        const uint32_t count = MIN(ENTRIES, avi->idx1_count - entry);
        if (!demux_read_at(video->fd, avi->idx1_pos + entry * ENTRY_SIZE,
                           entries, count * ENTRY_SIZE))
            break;
        for (uint32_t i = 0; i < count; i++, entry++)
        {
            if (search->frame_found && search->audio_found)
                return search->key_found;
            if (entry % CHECK_STEP == 0 && entry / CHECK_STEP == check_count &&
                check_count < check_room)
                checks[check_count++] = search->count;
            scan_entry(search, entries + i * ENTRY_SIZE);
        }
    }
    return search->frame_found && search->key_found;
}

static bool seek_by_index(struct movie *movie, struct stream *video,
                          struct stream *audio, uint32_t frame, uint32_t ms,
                          uint32_t *at)
{
    const uint32_t base = movie->avi.idx1_base;
    struct index_search search;

    if (!search_index(movie, video, audio, frame, ms, &search))
        return false;
    const uint32_t key_frame = search.count.key_frame;
    cursor_set(movie, video, base + search.count.key_offset, key_frame, 0);
    *at = frame_ms(&movie->avi, key_frame);
    if (!audio)
        return true;
    if (key_frame != frame)     /* a keyframe before: the audio from there */
        search_index(movie, video, audio, key_frame, *at, &search);
    if (search.audio_offset)
        cursor_set(movie, audio, base + search.audio_offset,
                   search.audio_chunks, search.audio_bytes);
    else
        walk_audio(movie, audio, search.place);
    return true;
}

static bool avi_seek(struct movie *movie, struct stream *video,
                     struct stream *audio, struct stream *text, uint32_t ms,
                     uint32_t *at)
{
    const struct avi_info *avi = &movie->avi;
    const uint32_t frame = (uint64_t)ms * avi->frame_rate /
                           ((uint64_t)avi->frame_scale * 1000);
    (void)text;

    if (avi->idx1_count)
    {
        if (seek_by_index(movie, video, audio, frame, ms, at))
            return true;
        /* not in the index: the data goes on in an OpenDML 'AVIX' */
        if (ALIGN2(avi->riff_end) + 12 > movie->file_size)
            return false;
    }
    if (!walk_video(movie, video, frame))
        return false;
    *at = frame_ms(avi, frame);
    if (audio)
        walk_audio(movie, audio, audio_at(movie, audio->track, *at));
    return true;
}

static uint32_t avi_tell(const struct stream *stream)
{
    return stream->avi.pos;
}

const struct demux_ops avi_ops = {
    .open = avi_open,
    .stream_init = avi_stream_init,
    .next = avi_next,
    .seek = avi_seek,
    .tell = avi_tell,
};
