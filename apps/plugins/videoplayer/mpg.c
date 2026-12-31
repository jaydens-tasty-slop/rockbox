/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: MPEG program streams (.mpg), and MPEG video by itself (.mpv,
 * .m2v)
 *
 * Packs of packets, each with its stream's id and maybe a time, in 90 kHz
 * ticks from an arbitrary start; no index. A seek halves its way to the
 * place by the packets' times, a little early: the decoder then waits for
 * a picture it can start from.
 *
 * Video by itself has no packets and no times: the decoder counts its
 * pictures. The time code of each group of pictures says where it is; where
 * those don't run, its place in the file has to do.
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
#include "video.h"

#define ID_PICTURE  0x00
#define ID_SEQUENCE 0xb3
#define ID_GROUP    0xb8        /* of pictures: starts with a time code */
#define ID_END      0xb9
#define ID_PACK     0xba
#define ID_PRIVATE1 0xbd        /* AC-3, DVD's PCM and subtitles */
#define ID_AUDIO    0xc0        /* .. 0xdf */
#define ID_VIDEO    0xe0        /* .. 0xef */

#define HEAD_SCAN   (512 * 1024)    /* the streams are found within it */
#define TAIL_SCAN   (256 * 1024)    /* and the last picture's time */
#define FIND_MAX    (64 * 1024)     /* from any place to the next pack */
#define HALVE_TO    (32 * 1024)
/* A seek starts this long before its time: over a group of pictures */
#define KEY_BACK_MS 1000

struct ps_packet {
    int id;
    uint32_t pos;               /* its header in the file */
    uint32_t data, end;         /* its payload in the file */
    bool timed;
    uint32_t pts;               /* 90 kHz / 2, so it fits */
};

static uint32_t rd_pts(const uint8_t *bytes)
{
    return ((uint32_t)(bytes[0] & 0x0e) << 28) | ((uint32_t)bytes[1] << 21) |
           ((uint32_t)(bytes[2] & 0xfe) << 13) | (bytes[3] << 6) |
           (bytes[4] >> 2);
}

/* A packet's header after its length: its time, if it has one. Returns how
 * long this part is. */
static uint32_t parse_fields(const uint8_t *fields, struct ps_packet *packet)
{
    const uint8_t *start = fields;

    if ((fields[0] & 0xc0) == 0x80)         /* MPEG-2 */
    {
        packet->timed = fields[1] & 0x80;
        if (packet->timed)
            packet->pts = rd_pts(fields + 3);
        return 3 + fields[2];
    }
    while (fields < start + 16 && *fields == 0xff)
        fields++;
    if ((fields[0] & 0xc0) == 0x40)         /* the decoder's buffer size */
        fields += 2;
    packet->timed = fields[0] & 0x20;
    if (packet->timed)
        packet->pts = rd_pts(fields);
    return fields - start + ((fields[0] & 0xf0) == 0x30 ? 10 :
                             packet->timed ? 5 : 1);
}

/* The packet at pos. Returns false if there is none. */
static bool packet_at(int fd, uint32_t file_size, uint32_t pos,
                      struct ps_packet *packet)
{
    uint8_t header[40];
    if (pos >= file_size)
        return false;
    uint32_t avail = MIN(sizeof(header), file_size - pos);
    const uint8_t *data = demux_peek(fd, pos, avail);
    if (!data)
        return false;
    rb->memset(header, 0, sizeof(header));
    rb->memcpy(header, data, avail);
    if (header[0] || header[1] || header[2] != 1 || header[3] < ID_END)
        return false;

    packet->id = header[3];
    packet->pos = pos;
    packet->timed = false;
    if (packet->id == ID_END)
    {
        packet->data = packet->end = pos + 4;
        return true;
    }
    if (packet->id == ID_PACK)
    {
        packet->data = packet->end = pos + ((header[4] & 0xc0) == 0x40 ?
                                            14 + (header[13] & 7) : 12);
        return true;
    }
    packet->end = MIN(pos + 6 + demux_rd16be(header + 4), file_size);
    packet->data = pos + 6;
    if (packet->id != ID_PRIVATE1 &&
        (packet->id < ID_AUDIO || packet->id > ID_VIDEO + 15))
        return true;
    packet->data = MIN(packet->data + parse_fields(header + 6, packet),
                       packet->end);
    return true;
}

/* The first start code of either id at or after pos, and before limit; 0 if
 * there is none (the file's own first is at 0 too, but nobody looks for
 * that) */
static uint32_t find_code(int fd, uint32_t pos, uint32_t limit, int id,
                          int or_id)
{
    while (pos + 4 <= limit)
    {
        uint32_t avail = MIN(512u, limit - pos);
        const uint8_t *data = demux_peek(fd, pos, avail);
        if (!data)
            return 0;
        for (uint32_t i = 0; i + 4 <= avail; i++)
            if (data[i + 2] == 1 && !data[i] && !data[i + 1] &&
                (data[i + 3] == id || data[i + 3] == or_id))
                return pos + i;
        pos += avail - 3;
    }
    return 0;
}

static uint32_t find_pack(int fd, uint32_t pos, uint32_t limit)
{
    return find_code(fd, pos, limit, ID_PACK, ID_PACK);
}

static uint32_t to_ms(const struct movie *movie, uint32_t pts)
{
    /* across the counter's end too */
    int32_t ticks = pts - movie->mpg.first_pts;
    return ticks > 0 ? (uint32_t)ticks / 45 : 0;
}

/* To the next packet with stream id's data, from *pos (left after it).
 * Past damage to the next pack. */
static bool next_of(const struct movie *movie, int fd, int id, uint32_t *pos,
                    uint32_t limit, struct ps_packet *packet)
{
    while (*pos < limit)
    {
        if (!packet_at(fd, movie->file_size, *pos, packet))
        {
            *pos = find_pack(fd, *pos + 1, MIN(limit, *pos + FIND_MAX));
            if (!*pos)
                return false;
            continue;
        }
        *pos = packet->end;
        if (packet->id == id && packet->data < packet->end)
            return true;
    }
    return false;
}

/* ---- opening ---- */

static struct track *add_track(struct movie *movie, enum track_type type,
                               int id, const char *codec)
{
    if (movie->ntracks >= MAX_TRACKS)
        return NULL;
    struct track *track = &movie->tracks[movie->ntracks++];
    track->type = type;
    track->id = id;
    rb->strcpy(track->codec, codec);
    return track;
}

/* The sequence header in a video packet: the picture's size and rate */
static bool video_format(struct movie *movie, int fd,
                         const struct ps_packet *packet)
{
    static const uint16_t frame_us[] = { 0, 41708, 41667, 40000, 33367, 33333,
                                         20000, 16683, 16667 };
    for (uint32_t at = packet->data; at + 12 <= packet->end; at++)
    {
        const uint8_t *header = demux_peek(fd, at, 12);
        if (!header)
            return false;
        if (header[0] || header[1] || header[2] != 1 || header[3] != 0xb3)
            continue;
        int width = (header[4] << 4) | (header[5] >> 4);
        int height = ((header[5] & 15) << 8) | header[6];
        struct track *track;
        if (!width || !height ||
            !(track = add_track(movie, TRACK_VIDEO, packet->id, "MPEG")))
            return false;
        track->video.codec = VC_MPEG;
        track->video.width = width;
        track->video.height = height;
        track->supported = true;
        if ((header[7] & 15) < ARRAYLEN(frame_us))
            movie->frame_us = frame_us[header[7] & 15];
        movie->video = movie->ntracks - 1;
        return true;
    }
    return false;
}

/* The first frame header in an audio packet */
static bool audio_format(struct movie *movie, int fd,
                         const struct ps_packet *packet)
{
    static const uint16_t rates[] = { 44100, 48000, 32000 };
    static const char names[][4] = { "MP3", "MP2", "MP1" };
    uint32_t avail = MIN(512u, packet->end - packet->data);
    const uint8_t *data = demux_peek(fd, packet->data, avail);
    for (uint32_t i = 0; data && i + 4 <= avail; i++)
    {
        const uint8_t *header = data + i;
        int layer = (header[1] >> 1) & 3, rate = (header[2] >> 2) & 3;
        /* 11 sync bits, no reserved value */
        if (header[0] != 0xff || (header[1] & 0xe0) != 0xe0 ||
            (header[1] & 0x18) == 0x08 ||
            !layer || rate == 3 || (header[2] >> 4) == 15 || !(header[2] >> 4))
            continue;
        struct track *track = add_track(movie, TRACK_AUDIO, packet->id,
                                        names[layer - 1]);
        if (!track)
            return false;
        struct aformat *format = &track->audio;
        format->codec = AC_MPA;
        format->channels = (header[3] >> 6) == 3 ? 1 : 2;
        format->rate = rates[rate] >> ((header[1] & 0x18) == 0x18 ? 0 :
                                  (header[1] & 0x18) == 0x10 ? 1 : 2);
        format->block_align = 1;
        format->samples_per_block = 1;
        track->supported = layer != 1;
        return true;
    }
    return false;
}

static bool known(const struct movie *movie, int id)
{
    for (int i = 0; i < movie->ntracks; i++)
        if (movie->tracks[i].id == id)
            return true;
    return false;
}

/* To the end of the last picture */
static void find_duration(struct movie *movie, int fd)
{
    const int id = movie->tracks[movie->video].id;
    struct ps_packet packet;
    uint32_t pos = movie->file_size > TAIL_SCAN ?
                   find_pack(fd, movie->file_size - TAIL_SCAN,
                             movie->file_size) : 0;

    while (next_of(movie, fd, id, &pos, movie->file_size, &packet))
        if (packet.timed)
            movie->duration = MAX(movie->duration,
                                  to_ms(movie, packet.pts) +
                                  (movie->frame_us + 500) / 1000);
}

static int mpg_open(struct movie *movie, int fd)
{
    struct ps_packet packet;
    uint32_t pos = 0, limit = MIN(movie->file_size, HEAD_SCAN), found = 0;
    bool timed = false, packets = false;

    movie->format = "MPEG";
    movie->pts = true;
    while (pos < limit)
    {
        if (!packet_at(fd, movie->file_size, pos, &packet))
        {
            pos = find_pack(fd, pos + 1, limit);
            if (!pos)
                break;
            continue;
        }
        pos = packet.end;
        packets = true;
        if (packet.data >= packet.end)
            continue;
        bool video = packet.id >= ID_VIDEO && packet.id < ID_VIDEO + 16;
        bool audio = packet.id >= ID_AUDIO && packet.id < ID_VIDEO;
        if (packet.timed && (video || audio) &&
            (!timed || (int32_t)(packet.pts - movie->mpg.first_pts) < 0))
        {
            movie->mpg.first_pts = packet.pts;
            timed = true;
        }
        if (!known(movie, packet.id) &&
            ((video && movie->video < 0 && video_format(movie, fd, &packet)) ||
             (audio && audio_format(movie, fd, &packet)) ||
             (packet.id == ID_PRIVATE1 &&
              add_track(movie, TRACK_AUDIO, packet.id, "AC-3"))))
            found = pos;
        /* the other streams start within a second or so of the video */
        if (movie->video >= 0 && pos > found + HEAD_SCAN / 4)
            break;
    }
    if (movie->video < 0)
        return packets ? DEMUX_ERR_NO_VIDEO : DEMUX_ERR_FORMAT;

    find_duration(movie, fd);
    return DEMUX_OK;
}

/* ---- playing ---- */

static void mpg_stream_init(struct movie *movie, struct stream *stream)
{
    (void)movie;
    stream->mpg.pos = 0;
    stream->mpg.ms = 0;
}

static bool mpg_next(struct movie *movie, struct stream *stream,
                     struct packet *packet)
{
    struct mpg_cursor *cursor = &stream->mpg;
    struct ps_packet found;
    uint32_t limit = stream->limit ? stream->limit : movie->file_size;

    demux_skip(stream);
    if (!next_of(movie, stream->fd, movie->tracks[stream->track].id,
                 &cursor->pos, limit, &found) ||
        rb->lseek(stream->fd, found.data, SEEK_SET) != (off_t)found.data)
        return false;
    if (found.timed)
        cursor->ms = to_ms(movie, found.pts);
    cursor->cur = found.pos;
    stream->left = packet->size = found.end - found.data;
    /* a picture's own time only: the decoder counts on from the last */
    packet->ms = found.timed || stream->track != movie->video ? cursor->ms
                                                              : NO_TIME;
    packet->dur_ms = 0;
    packet->key = false;
    return true;
}

static bool mpg_seek(struct movie *movie, struct stream *video,
                     struct stream *audio, struct stream *text, uint32_t ms,
                     uint32_t *at)
{
    const int id = movie->tracks[movie->video].id;
    const uint32_t from = ms > KEY_BACK_MS ? ms - KEY_BACK_MS : 0;
    uint32_t low = 0, high = movie->file_size;
    struct ps_packet found;

    (void)text;
    while (from && high - low > HALVE_TO)
    {
        uint32_t mid = low + (high - low) / 2;
        uint32_t start = find_pack(video->fd, mid, high), pos = start;
        do
            found.timed = false;
        while (start && next_of(movie, video->fd, id, &pos, high, &found) &&
               !found.timed);
        if (found.timed && to_ms(movie, found.pts) <= from)
            low = start;
        else
            high = mid;
    }
    demux_skip(video);
    video->mpg.pos = low;
    video->mpg.ms = *at = from;
    if (audio)
    {
        /* its last packet at or before ms */
        struct packet packet;
        struct mpg_cursor on = { low, 0, 0 };
        audio->mpg = on;
        while (mpg_next(movie, audio, &packet) && packet.ms <= ms)
            on = (struct mpg_cursor){ audio->mpg.cur, 0, packet.ms };
        demux_skip(audio);
        audio->mpg = on;
    }
    return true;
}

static uint32_t mpg_tell(const struct stream *stream)
{
    return stream->mpg.pos;
}

const struct demux_ops mpg_ops = {
    mpg_open, mpg_stream_init, mpg_next, mpg_seek, mpg_tell
};

/* ---- video by itself ---- */

#define CHUNK       (16 * 1024)     /* read as one packet */

/* The time code of the group of pictures at pos, in pictures; it may drop
 * numbers to keep up with a clock (29.97 pictures a second) */
static uint32_t group_picture(const struct movie *movie, int fd, uint32_t pos)
{
    const uint8_t *header = demux_peek(fd, pos, 8);
    if (!header)
        return 0;
    const uint32_t code = demux_rd32be(header + 4);
    const uint32_t minutes = ((code >> 26) & 31) * 60 + ((code >> 20) & 63);
    const uint32_t seconds = minutes * 60 + ((code >> 13) & 63);
    const uint32_t rate = (1000000 + movie->frame_us / 2) / movie->frame_us;
    const uint32_t dropped = code >> 31 ? 2 * (minutes - minutes / 10) : 0;
    return seconds * rate + ((code >> 7) & 63) - dropped;
}

/* When the first picture after pos is shown, where a group starts: its number
 * in the group is in its own header */
static uint32_t picture_ms(const struct movie *movie, int fd, uint32_t pos)
{
    if (!movie->mpg.first_group)
        return (uint64_t)movie->duration * pos / movie->file_size;

    const uint32_t number = group_picture(movie, fd, pos);
    const uint32_t at = find_code(fd, pos, MIN(pos + 512, movie->file_size),
                                  ID_PICTURE, ID_PICTURE);
    const uint8_t *picture = at ? demux_peek(fd, at, 6) : NULL;
    const uint32_t in_group = picture ? demux_rd16be(picture + 4) >> 6 : 0;

    if (number < movie->mpg.first_picture)
        return 0;
    return (uint64_t)(number - movie->mpg.first_picture + in_group) *
           movie->frame_us / 1000;
}

/* To the end of the last picture: the last group's time and the pictures
 * after it. Returns false if the time codes don't run. */
static bool duration_by_groups(struct movie *movie, int fd)
{
    const uint32_t size = movie->file_size;
    uint32_t pos = size > TAIL_SCAN ? size - TAIL_SCAN : 1;
    uint32_t number = 0, group = 0, pictures = 0;

    while ((pos = find_code(fd, pos, size, ID_GROUP, ID_PICTURE)))
    {
        const uint8_t *code = demux_peek(fd, pos, 4);
        if (code && code[3] == ID_GROUP)
        {
            group = pos;
            number = group_picture(movie, fd, pos);
            pictures = 0;
        }
        else
            pictures++;
        pos += 4;
    }
    if (!group || (number <= movie->mpg.first_picture &&
                   group != movie->mpg.first_group))
        return false;
    movie->duration = (uint64_t)(number - movie->mpg.first_picture +
                                 pictures) * movie->frame_us / 1000;
    return true;
}

/* As if the rest of the file were like its start */
static void estimate_duration(struct movie *movie, int fd)
{
    const uint32_t head = MIN(movie->file_size, HEAD_SCAN);
    uint32_t pos = 1, pictures = 0;

    while ((pos = find_code(fd, pos, head, ID_PICTURE, ID_PICTURE)))
    {
        pictures++;
        pos += 4;
    }
    movie->duration = (uint64_t)pictures * movie->frame_us / 1000 *
                      movie->file_size / head;
}

/* The sequence header and its extensions, up to the first picture's or
 * group's: the decoder's setup */
static void read_setup(struct movie *movie, int fd)
{
    const uint32_t end = find_code(fd, 1, VEXTRA_MAX + 4, ID_GROUP,
                                   ID_PICTURE);
    if (end && demux_read_at(fd, 0, movie->vextra, end))
        movie->vextra_len = end;
}

static int mpv_open(struct movie *movie, int fd)
{
    const struct ps_packet all = {
        .id = ID_VIDEO, .end = MIN(movie->file_size, HEAD_SCAN)
    };

    movie->format = "MPEG video";
    movie->pts = true;
    if (!video_format(movie, fd, &all))
        return DEMUX_ERR_NO_VIDEO;
    if (!movie->frame_us)
        return DEMUX_ERR_FORMAT;
    read_setup(movie, fd);
    movie->mpg.first_group = find_code(fd, 1, all.end, ID_GROUP, ID_GROUP);
    if (movie->mpg.first_group)
        movie->mpg.first_picture = group_picture(movie, fd,
                                                 movie->mpg.first_group);
    if (!movie->mpg.first_group || !duration_by_groups(movie, fd))
    {
        movie->mpg.first_group = 0;
        estimate_duration(movie, fd);
    }
    return DEMUX_OK;
}

static void mpv_stream_init(struct movie *movie, struct stream *stream)
{
    stream->mpg.pos = 0;
    stream->mpg.ms = picture_ms(movie, stream->fd, movie->mpg.first_group);
}

static bool mpv_next(struct movie *movie, struct stream *stream,
                     struct packet *packet)
{
    struct mpg_cursor *cursor = &stream->mpg;

    demux_skip(stream);
    if (cursor->pos >= movie->file_size ||
        rb->lseek(stream->fd, cursor->pos, SEEK_SET) != (off_t)cursor->pos)
        return false;
    cursor->cur = cursor->pos;
    /* to a sector's end: whole sectors go straight in */
    stream->left = packet->size = MIN(CHUNK - (cursor->pos & 511),
                                      movie->file_size - cursor->pos);
    cursor->pos += packet->size;
    packet->ms = cursor->ms;        /* after a seek; the decoder counts on */
    cursor->ms = NO_TIME;
    packet->dur_ms = 0;
    packet->key = false;
    return true;
}

static bool mpv_seek(struct movie *movie, struct stream *video,
                     struct stream *audio, struct stream *text, uint32_t ms,
                     uint32_t *at)
{
    const uint32_t from = ms > KEY_BACK_MS ? ms - KEY_BACK_MS : 0;
    const int start = movie->mpg.first_group ? ID_GROUP : ID_SEQUENCE;
    uint32_t low = 0, high = movie->file_size;

    (void)audio;
    (void)text;
    if (!video)
        return false;
    while (from && high - low > HALVE_TO)
    {
        uint32_t mid = low + (high - low) / 2;
        uint32_t group = find_code(video->fd, mid, high, start, start);
        if (group && picture_ms(movie, video->fd, group) <= from)
            low = group;
        else
            high = mid;
    }
    demux_skip(video);
    mpv_stream_init(movie, video);
    if (low)
    {
        video->mpg.pos = low;
        video->mpg.ms = picture_ms(movie, video->fd, low);
    }
    *at = video->mpg.ms;
    return true;
}

const struct demux_ops mpv_ops = {
    mpv_open, mpv_stream_init, mpv_next, mpv_seek, mpg_tell
};
