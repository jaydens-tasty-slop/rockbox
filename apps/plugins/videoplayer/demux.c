/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player containers: the parts they share.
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
#include "demux.h"
#include "stats.h"

#define FCC(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 8) | \
                         ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))

#define WAVE_FORMAT_PCM        0x0001
#define WAVE_FORMAT_IMA_ADPCM  0x0011
#define WAVE_FORMAT_MPEG       0x0050
#define WAVE_FORMAT_MPEGLAYER3 0x0055
#define WAVE_FORMAT_EXTENSIBLE 0xfffe
#define BI_RGB       0
#define BI_BITFIELDS 3

/* rb->read, timed for the statistics */
static ssize_t file_read(int fd, void *buf, size_t len)
{
    uint32_t started = stats_us();
    ssize_t got = rb->read(fd, buf, len);
    stats_time(ST_READ, started);
    return got;
}

bool demux_read_at(int fd, uint32_t pos, void *buf, uint32_t len)
{
    return rb->lseek(fd, pos, SEEK_SET) == (off_t)pos &&
           file_read(fd, buf, len) == (ssize_t)len;
}

/* A sector-aligned window on the file: every handle reads the same file */
static struct {
    uint32_t pos, len;
    uint8_t buf[1024];
} window;

const uint8_t *demux_peek(int fd, uint32_t pos, uint32_t len)
{
    if (pos < window.pos || pos + len > window.pos + window.len)
    {
        uint32_t base = pos & ~511u;
        ssize_t got = -1;
        if (rb->lseek(fd, base, SEEK_SET) == (off_t)base)
            got = file_read(fd, window.buf, sizeof(window.buf));
        window.pos = base;
        window.len = got > 0 ? got : 0;
        if (pos + len > window.pos + window.len)
            return NULL;
    }
    return window.buf + (pos - window.pos);
}

/* One of the boxes an MP4 or QuickTime file starts with? */
static bool is_mp4_box(const uint8_t *type)
{
    static const char types[][5] = { "ftyp", "moov", "mdat", "wide", "free",
                                     "skip" };
    for (unsigned i = 0; i < ARRAYLEN(types); i++)
        if (!rb->memcmp(type, types[i], 4))
            return true;
    return false;
}

int demux_open(struct movie *movie, int fd)
{
    uint8_t header[12];

    rb->memset(movie, 0, sizeof(*movie));
    movie->video = -1;
    window.len = 0;
    movie->file_size = rb->ffilesize(fd);
    if (!demux_read_at(fd, 0, header, sizeof(header)))
        return DEMUX_ERR_READ;
    if (!rb->memcmp(header, "RIFF", 4) && !rb->memcmp(header + 8, "AVI ", 4))
        movie->ops = &avi_ops;
    else if (demux_rd32be(header) == 0x1a45dfa3)
        movie->ops = &mkv_ops;
    else if (is_mp4_box(header + 4))
        movie->ops = &mp4_ops;
#ifdef HAVE_VIDEOPLAYER_MPG
    else if (demux_rd32be(header) == 0x1b3)     /* a sequence header */
        movie->ops = &mpv_ops;
    else
        movie->ops = &mpg_ops;      /* a recording may start anywhere */
#else
    else
        return DEMUX_ERR_FORMAT;
#endif
    return movie->ops->open(movie, fd);
}

const char *demux_strerror(int err)
{
    switch (err)
    {
    case DEMUX_ERR_READ:     return "Read error";
    case DEMUX_ERR_FORMAT:   return "Not a video file this player knows";
    case DEMUX_ERR_NO_VIDEO: return "No video in this file";
    case DEMUX_ERR_VCODEC:   return "Video format not supported";
    case DEMUX_ERR_MEMORY:   return "Not enough memory";
    default:                 return "Error";
    }
}

void demux_stream_init(struct movie *movie, struct stream *stream, int fd,
                       int track)
{
    rb->memset(stream, 0, sizeof(*stream));
    stream->fd = fd;
    stream->track = track;
    if (track >= 0)
        movie->ops->stream_init(movie, stream);
}

int32_t demux_read(struct stream *stream, void *buf, uint32_t len)
{
    uint8_t *bytes = buf;
    uint32_t prefix;

    len = MIN(len, stream->left);
    prefix = MIN(len, stream->prefix_left);
    rb->memcpy(bytes, stream->prefix, prefix);
    stream->prefix += prefix;
    stream->prefix_left -= prefix;
    stream->left -= prefix;
    if (len == prefix)
        return prefix;
    ssize_t got = file_read(stream->fd, bytes + prefix, len - prefix);
    if (got > 0)
    {
        stream->left -= got;
        return prefix + got;
    }
    stream->left = 0;    /* a read error drops the rest of the packet */
    return prefix ? (int32_t)prefix : got;
}

void demux_skip(struct stream *stream)
{
    stream->left = 0;
    stream->prefix_left = 0;
}

/* ---- codec descriptions shared by AVI and Matroska ---- */

static void fourcc_name(char *buf, uint32_t fourcc)
{
    for (int i = 0; i < 4; i++)
    {
        char letter = fourcc >> (8 * i);
        buf[i] = (letter >= ' ' && letter <= '~') ? letter : '?';
    }
    buf[4] = '\0';
}

static bool fcc_is(uint32_t fourcc, const uint32_t *names, unsigned count)
{
    fourcc &= 0xdfdfdfdf;  /* upper case */
    for (unsigned i = 0; i < count; i++)
        if (fourcc == (names[i] & 0xdfdfdfdf))
            return true;
    return false;
}

static bool is_mjpeg(uint32_t fourcc)
{
    static const uint32_t names[] = {
        FCC('M','J','P','G'), FCC('A','V','R','N'), FCC('D','M','B','1'),
        FCC('I','J','P','G'), FCC('J','P','G','L'), FCC('A','V','D','J'),
    };
    return fcc_is(fourcc, names, ARRAYLEN(names));
}

static bool is_mpeg(uint32_t fourcc)
{
    static const uint32_t names[] = {
        FCC('M','P','G','1'), FCC('M','P','G','2'), FCC('P','I','M','1'),
        FCC('M','P','E','G'), FCC('M','P','2','V'), FCC('M','P','1','V'),
        0x10000001, 0x10000002,     /* DirectShow MPEG-1/2 video */
    };
    return fcc_is(fourcc, names, ARRAYLEN(names));
}

bool demux_parse_bitmap(struct track *track, const uint8_t *bitmap,
                        uint32_t size, uint32_t handler)
{
    if (size < 20)
        return false;
    int32_t width = demux_rd32le(bitmap + 4), height = demux_rd32le(bitmap + 8);
    int bits = demux_rd16le(bitmap + 14);
    uint32_t compression = demux_rd32le(bitmap + 16);
    enum vcodec codec = VC_NONE;

    track->type = TRACK_VIDEO;
    if (is_mjpeg(compression) || is_mjpeg(handler))
        codec = VC_MJPEG;
    else if (is_mpeg(compression) || is_mpeg(handler))
        codec = VC_MPEG;
    else if (compression == BI_RGB && bits == 16)
        codec = VC_RGB555;
    else if (compression == BI_RGB && bits == 24)
        codec = VC_BGR24;
    else if (compression == BI_BITFIELDS && bits == 16)
        codec = (size >= 44 && demux_rd32le(bitmap + 40) == 0x7c00) ?
                VC_RGB555 : VC_RGB565;

    if (compression == BI_RGB || compression == BI_BITFIELDS)
        rb->snprintf(track->codec, sizeof(track->codec), "RGB%d", bits);
    else
        fourcc_name(track->codec, compression > 0xff ? compression : handler);
    if (codec == VC_NONE || width <= 0 || width > 4096 ||
        height == 0 || height < -4096 || height > 4096)
        return false;

    track->video.codec = codec;
    track->video.width = width;
    /* DIBs are stored bottom-up unless the height is negative */
    track->video.bottom_up = codec != VC_MJPEG && codec != VC_MPEG &&
                             height > 0;
    track->video.height = height < 0 ? -height : height;
    track->supported = true;
    return true;
}

static void wave_codec_name(char *buf, uint16_t tag)
{
    const char *name = NULL;

    switch (tag)
    {
    case WAVE_FORMAT_PCM:        name = "PCM"; break;
    case WAVE_FORMAT_IMA_ADPCM:  name = "IMA ADPCM"; break;
    case WAVE_FORMAT_MPEG:       name = "MP2"; break;
    case WAVE_FORMAT_MPEGLAYER3: name = "MP3"; break;
    case 0x00ff: case 0x1610:    name = "AAC"; break;
    case 0x2000:                 name = "AC-3"; break;
    case 0x0160: case 0x0161:    name = "WMA"; break;
    }
    if (name)
        rb->strcpy(buf, name);
    else
        rb->snprintf(buf, CODEC_NAME_LEN, "0x%04x", tag);
}

bool demux_parse_wave(struct track *track, const uint8_t *wave, uint32_t size)
{
    if (size < 16)
        return false;
    uint16_t tag = demux_rd16le(wave);
    int channels = demux_rd16le(wave + 2);
    uint32_t rate = demux_rd32le(wave + 4);
    uint32_t align = demux_rd16le(wave + 12);
    int bits = demux_rd16le(wave + 14);
    struct aformat *format = &track->audio;

    track->type = TRACK_AUDIO;
    if (tag == WAVE_FORMAT_EXTENSIBLE && size >= 26)
        tag = demux_rd16le(wave + 24);  /* first bytes of the SubFormat GUID */
    wave_codec_name(track->codec, tag);
    if (channels < 1 || channels > 2 || rate < 1000 || rate > 192000)
        return false;

    if (tag == WAVE_FORMAT_PCM && (bits == 8 || bits == 16))
    {
        format->codec = AC_PCM;
        format->block_align = channels * bits / 8;
        format->samples_per_block = 1;
    }
    else if (tag == WAVE_FORMAT_IMA_ADPCM && bits == 4 &&
             align > 4u * channels &&
             (align - 4 * channels) % (4 * channels) == 0)
    {
        format->codec = AC_IMA_WAV;
        format->block_align = align;
        /* the header sample plus two per data byte */
        format->samples_per_block = (align - 4 * channels) * 2 / channels + 1;
    }
    else if (tag == WAVE_FORMAT_MPEG)
    {
        format->codec = AC_MPA;      /* the frame headers say the rest */
        format->block_align = 1;
        format->samples_per_block = 1;
    }
    else
        return false;

    format->channels = channels;
    format->bits = bits;
    format->rate = rate;
    track->supported = true;
    return true;
}

void demux_track_label(const struct track *track, char *buf, size_t size)
{
    const char *separator = track->lang[0] && track->name[0] ? ": " : "";
    if (!track->lang[0] && !track->name[0])
        rb->snprintf(buf, size, "Track %d (%s)", track->id, track->codec);
    else
        rb->snprintf(buf, size, "%s%s%s", track->lang, separator, track->name);
}
