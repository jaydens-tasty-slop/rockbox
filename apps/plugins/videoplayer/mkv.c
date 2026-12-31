/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: Matroska (and WebM, to name its codecs). Packets come from
 * walking the clusters' blocks; seeks start from a sparse copy of the cues.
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

#define ID_EBML             0x1a45dfa3
#define ID_DOCTYPE          0x4282
#define ID_SEGMENT          0x18538067
#define ID_SEEKHEAD         0x114d9b74
#define ID_SEEK             0x4dbb
#define ID_SEEKID           0x53ab
#define ID_SEEKPOSITION     0x53ac
#define ID_INFO             0x1549a966
#define ID_TIMESTAMPSCALE   0x2ad7b1
#define ID_DURATION         0x4489
#define ID_TITLE            0x7ba9
#define ID_TRACKS           0x1654ae6b
#define ID_TRACKENTRY       0xae
#define ID_TRACKNUMBER      0xd7
#define ID_TRACKTYPE        0x83
#define ID_FLAGENABLED      0xb9
#define ID_FLAGDEFAULT      0x88
#define ID_DEFAULTDURATION  0x23e383
#define ID_NAME             0x536e
#define ID_LANGUAGE         0x22b59c
#define ID_CODECID          0x86
#define ID_CODECPRIVATE     0x63a2
#define ID_VIDEO            0xe0
#define ID_PIXELWIDTH       0xb0
#define ID_PIXELHEIGHT      0xba
#define ID_AUDIO            0xe1
#define ID_SAMPLINGFREQ     0xb5
#define ID_CHANNELS         0x9f
#define ID_BITDEPTH         0x6264
#define ID_CONTENTENCODINGS 0x6d80
#define ID_CONTENTENCODING  0x6240
#define ID_COMPRESSION      0x5034
#define ID_COMPALGO         0x4254
#define ID_COMPSETTINGS     0x4255
#define ID_ENCRYPTION       0x5035
#define ID_CUES             0x1c53bb6b
#define ID_CUEPOINT         0xbb
#define ID_CUETIME          0xb3
#define ID_CUETRACKPOSITIONS 0xb7
#define ID_CUETRACK         0xf7
#define ID_CUECLUSTERPOSITION 0xf1
#define ID_CHAPTERS         0x1043a770
#define ID_EDITIONENTRY     0x45b9
#define ID_CHAPTERATOM      0xb6
#define ID_CHAPTERTIMESTART 0x91
#define ID_CLUSTER          0x1f43b675
#define ID_TIMESTAMP        0xe7
#define ID_SIMPLEBLOCK      0xa3
#define ID_BLOCKGROUP       0xa0
#define ID_BLOCK            0xa1
#define ID_BLOCKDURATION    0x9b
#define ID_REFERENCEBLOCK   0xfb

#define MKV_CUES            256
#define TRACK_VIDEO_TYPE    1
#define TRACK_AUDIO_TYPE    2
#define TRACK_TEXT_TYPE     17

/* the file handle peek() reads with */
static int rd_fd;

static inline const uint8_t *peek(uint32_t pos, uint32_t len)
{
    return demux_peek(rd_fd, pos, len);
}

struct element {
    uint32_t id;
    uint32_t data, end;         /* end: clipped to the parent's */
};

static int vint_len(uint8_t first)
{
    int len = 1;
    while (len <= 8 && !(first & (0x80 >> (len - 1))))
        len++;
    return len;
}

/* A variable-size integer, the length marker taken off; 0 if bad */
static int vint(const uint8_t *data, int avail, uint64_t *value)
{
    int len = vint_len(data[0]);
    if (len > 8 || len > avail)
        return 0;
    uint64_t bits = data[0] & (0xff >> len);
    for (int i = 1; i < len; i++)
        bits = (bits << 8) | data[i];
    *value = bits;
    return len;
}

/* The element at pos inside a parent ending at limit */
static bool element_at(uint32_t pos, uint32_t limit, struct element *element)
{
    if (pos + 2 > limit)
        return false;
    uint32_t avail = MIN(12u, limit - pos);
    const uint8_t *header = peek(pos, avail);
    if (!header)
        return false;
    int id_len = vint_len(header[0]);
    if (id_len > 4 || (uint32_t)id_len >= avail)
        return false;
    uint32_t id = 0;
    for (int i = 0; i < id_len; i++)
        id = (id << 8) | header[i];
    uint64_t size;
    int size_len = vint(header + id_len, avail - id_len, &size);
    if (!size_len)
        return false;
    /* all ones: the size is unknown (it goes on to the parent's end) */
    bool unknown = size == (((uint64_t)1 << (7 * size_len)) - 1);
    element->id = id;
    element->data = pos + id_len + size_len;
    if (element->data > limit)
        return false;
    element->end = unknown || size > limit - element->data ?
                   limit : element->data + size;
    return true;
}

static uint64_t read_uint(const struct element *element)
{
    uint32_t len = MIN(element->end - element->data, 8u);
    const uint8_t *data = peek(element->data, len);
    uint64_t value = 0;
    for (uint32_t i = 0; data && i < len; i++)
        value = (value << 8) | data[i];
    return value;
}

/* A float's whole part */
static uint64_t read_float(const struct element *element)
{
    uint64_t bits = read_uint(element);
    int exponent, mantissa_bits;
    if (element->end - element->data == 4)
    {
        exponent = ((bits >> 23) & 0xff) - 127;
        mantissa_bits = 23;
    }
    else
    {
        exponent = ((bits >> 52) & 0x7ff) - 1023;
        mantissa_bits = 52;
    }
    if (exponent < 0 || (bits >> 63 && mantissa_bits == 52) ||
        (bits >> 31 && mantissa_bits == 23))
        return 0;
    const uint64_t one = (uint64_t)1 << mantissa_bits;
    const uint64_t mantissa = (bits & (one - 1)) | one;
    if (exponent >= 63)
        return UINT64_MAX;
    if (exponent < mantissa_bits)
        return mantissa >> (mantissa_bits - exponent);
    return mantissa << MIN(exponent - mantissa_bits, 63 - mantissa_bits);
}

static void read_string(const struct element *element, char *buf, size_t size)
{
    uint32_t len = MIN(element->end - element->data, (uint32_t)size - 1);
    const uint8_t *data = peek(element->data, len);
    if (!data)
        len = 0;
    rb->memcpy(buf, data, len);
    buf[len] = '\0';
}

#define FOR_CHILDREN(parent, child) \
    for (uint32_t pos_ = (parent)->data; \
         element_at(pos_, (parent)->end, &(child)); \
         pos_ = (child).end)

/* ---- headers ---- */

static const struct { const char *id; const char *name; } other_codecs[] = {
    { "V_MPEG4/ISO/AVC", "H.264" }, { "V_MPEGH/ISO/HEVC", "H.265" },
    { "V_MPEG4/ISO", "MPEG-4" }, { "V_VP8", "VP8" }, { "V_VP9", "VP9" },
    { "V_AV1", "AV1" }, { "V_THEORA", "Theora" }, { "V_MS/VFW", "VfW" },
    { "A_MPEG/L3", "MP3" }, { "A_AAC", "AAC" }, { "A_AC3", "AC-3" },
    { "A_EAC3", "E-AC-3" }, { "A_DTS", "DTS" }, { "A_VORBIS", "Vorbis" },
    { "A_OPUS", "Opus" }, { "A_FLAC", "FLAC" }, { "A_TRUEHD", "TrueHD" },
    { "S_VOBSUB", "VobSub" }, { "S_HDMV/PGS", "PGS" },
};

struct track_info {
    char codec_id[32];
    uint32_t priv, priv_len;    /* CodecPrivate */
    uint32_t width, height;
    uint32_t rate, channels, bits;
    uint64_t default_duration;  /* ns per frame */
    bool enabled;
    bool encoded;               /* compressed or encrypted: no */
};

static void parse_encodings(struct movie *movie, int track,
                            const struct element *encodings,
                            struct track_info *info)
{
    struct element encoding, part, setting;
    FOR_CHILDREN(encodings, encoding)
    {
        if (encoding.id != ID_CONTENTENCODING)
            continue;
        FOR_CHILDREN(&encoding, part)
        {
            if (part.id == ID_ENCRYPTION)
                info->encoded = true;
            if (part.id != ID_COMPRESSION)
                continue;
            uint64_t algo = 0;
            struct element settings = { 0, 0, 0 };
            FOR_CHILDREN(&part, setting)
            {
                if (setting.id == ID_COMPALGO)
                    algo = read_uint(&setting);
                else if (setting.id == ID_COMPSETTINGS)
                    settings = setting;
            }
            uint32_t len = settings.end - settings.data;
            const uint8_t *data = len ? peek(settings.data, len) : NULL;
            if (algo != 3 || len > MKV_PREFIX_MAX || (len && !data))
                info->encoded = true;     /* zlib, bzip2, LZO: not here */
            else
            {
                rb->memcpy(movie->mkv.prefix[track], data, len);
                movie->mkv.prefix_len[track] = len;
            }
        }
    }
}

/* These set the codec and its name if this player knows it; else there is
 * none (VC_NONE, AC_NONE, SC_NONE: 0) */
static bool set_video_codec(struct track *track, const struct track_info *info)
{
    const char *id = info->codec_id;

    if (!rb->strcmp(id, "V_MS/VFW/FOURCC"))
    {
        const uint8_t *bitmap = info->priv_len >= 40 ? peek(info->priv, 40)
                                                     : NULL;
        return bitmap && demux_parse_bitmap(track, bitmap, 40, 0);
    }
    if (!rb->strcmp(id, "V_MJPEG"))
    {
        track->video.codec = VC_MJPEG;
        rb->strcpy(track->codec, "MJPEG");
    }
    else if (!rb->strcmp(id, "V_MPEG1") || !rb->strcmp(id, "V_MPEG2"))
    {
        track->video.codec = VC_MPEG;
        rb->strcpy(track->codec, id[6] == '1' ? "MPEG-1" : "MPEG-2");
    }
    track->video.width = info->width;
    track->video.height = info->height;
    return track->video.codec != VC_NONE && info->width && info->height &&
           info->width <= 4096 && info->height <= 4096;
}

static bool set_audio_codec(struct track *track, const struct track_info *info)
{
    const char *id = info->codec_id;
    struct aformat *format = &track->audio;

    format->channels = info->channels ? info->channels : 1;
    format->rate = info->rate ? info->rate : 8000;
    format->bits = info->bits;
    format->block_align = 1;
    format->samples_per_block = 1;
    if (!rb->strcmp(id, "A_MS/ACM"))
    {
        const uint32_t len = MIN(info->priv_len, 40u);
        const uint8_t *wave = len >= 16 ? peek(info->priv, len) : NULL;
        return wave && demux_parse_wave(track, wave, len);
    }
    if (!rb->strcmp(id, "A_MPEG/L2") || !rb->strcmp(id, "A_MPEG/L1"))
    {
        format->codec = AC_MPA;
        rb->strcpy(track->codec, id[8] == '2' ? "MP2" : "MP1");
    }
    else if (!rb->strncmp(id, "A_PCM/INT/", 10) &&
             (info->bits == 16 || (info->bits == 8 && id[10] == 'L')))
    {
        format->codec = AC_PCM;
        format->big_endian = id[10] == 'B';
        format->block_align = format->channels * info->bits / 8;
        rb->strcpy(track->codec, "PCM");
    }
    return format->codec != AC_NONE && format->channels <= 2 &&
           format->rate >= 1000 && format->rate <= 192000;
}

static bool set_text_codec(struct track *track, const struct track_info *info)
{
    const char *id = info->codec_id;

    if (!rb->strcmp(id, "S_TEXT/UTF8") || !rb->strcmp(id, "S_TEXT/WEBVTT"))
    {
        track->text = SC_TEXT;
        rb->strcpy(track->codec, id[7] == 'U' ? "SRT" : "WebVTT");
    }
    else if (!rb->strcmp(id, "S_TEXT/ASS") || !rb->strcmp(id, "S_TEXT/SSA") ||
             !rb->strcmp(id, "S_ASS") || !rb->strcmp(id, "S_SSA"))
    {
        track->text = SC_ASS;
        rb->strcpy(track->codec, "ASS");
    }
    return track->text != SC_NONE;
}

/* The name of a codec that does not play, for the message */
static void name_other_codec(struct track *track, const char *id)
{
    for (unsigned i = 0; i < ARRAYLEN(other_codecs); i++)
    {
        const char *start = other_codecs[i].id;
        if (!rb->strncmp(id, start, rb->strlen(start)))
        {
            rb->strlcpy(track->codec, other_codecs[i].name,
                        sizeof(track->codec));
            return;
        }
    }
    rb->strlcpy(track->codec, id + (id[0] && id[1] == '_' ? 2 : 0),
                sizeof(track->codec));
}

static void set_codec(struct track *track, const struct track_info *info)
{
    /* the headers of these two give a name; their tracks play even if the
     * file says that they are off */
    const bool own_header = !rb->strcmp(info->codec_id, "V_MS/VFW/FOURCC") ||
                            !rb->strcmp(info->codec_id, "A_MS/ACM");
    const bool known =
        track->type == TRACK_VIDEO ? set_video_codec(track, info) :
        track->type == TRACK_AUDIO ? set_audio_codec(track, info) :
                                     set_text_codec(track, info);

    track->supported = known && !info->encoded &&
                       (info->enabled || own_header);
    if (!known && !own_header)
        name_other_codec(track, info->codec_id);
}

static void parse_video(const struct element *settings,
                        struct track_info *info)
{
    struct element field;
    FOR_CHILDREN(settings, field)
    {
        if (field.id == ID_PIXELWIDTH)
            info->width = read_uint(&field);
        else if (field.id == ID_PIXELHEIGHT)
            info->height = read_uint(&field);
    }
}

static void parse_audio(const struct element *settings,
                        struct track_info *info)
{
    struct element field;
    FOR_CHILDREN(settings, field)
    {
        if (field.id == ID_SAMPLINGFREQ)
            info->rate = read_float(&field);
        else if (field.id == ID_CHANNELS)
            info->channels = read_uint(&field);
        else if (field.id == ID_BITDEPTH)
            info->bits = read_uint(&field);
    }
}

/* The track last read is the one to show */
static void take_video(struct movie *movie, const struct track_info *info)
{
    /* MPEG: its sequence header (after a BITMAPINFOHEADER for VfW) */
    const uint32_t skip = !rb->strcmp(info->codec_id, "V_MS/VFW/FOURCC") ?
                          40 : 0;
    const uint32_t len = info->priv_len > skip ?
                         MIN(info->priv_len - skip, VEXTRA_MAX) : 0;
    const uint8_t *data = len ? peek(info->priv + skip, len) : NULL;

    movie->video = movie->ntracks;
    if (info->default_duration)
        movie->frame_us = info->default_duration / 1000;
    movie->vextra_len = data ? len : 0;
    if (data)
        rb->memcpy(movie->vextra, data, len);
}

/* The track's fields. Returns its type. */
static uint64_t parse_track_fields(struct movie *movie,
                                   const struct element *entry,
                                   struct track_info *info)
{
    struct track *track = &movie->tracks[movie->ntracks];
    struct element field;
    uint64_t type = 0;

    FOR_CHILDREN(entry, field)
    {
        switch (field.id)
        {
        case ID_TRACKNUMBER:
            track->id = read_uint(&field);
            break;
        case ID_TRACKTYPE:
            type = read_uint(&field);
            break;
        case ID_FLAGENABLED:
            info->enabled = read_uint(&field);
            break;
        case ID_FLAGDEFAULT:
            track->is_default = read_uint(&field);
            break;
        case ID_DEFAULTDURATION:
            info->default_duration = read_uint(&field);
            break;
        case ID_NAME:
            read_string(&field, track->name, sizeof(track->name));
            break;
        case ID_LANGUAGE:
            read_string(&field, track->lang, sizeof(track->lang));
            break;
        case ID_CODECID:
            read_string(&field, info->codec_id, sizeof(info->codec_id));
            break;
        case ID_CODECPRIVATE:
            info->priv = field.data;
            info->priv_len = field.end - field.data;
            break;
        case ID_VIDEO:
            parse_video(&field, info);
            break;
        case ID_AUDIO:
            parse_audio(&field, info);
            break;
        case ID_CONTENTENCODINGS:
            parse_encodings(movie, movie->ntracks, &field, info);
            break;
        }
    }
    return type;
}

static void parse_track(struct movie *movie, const struct element *entry)
{
    struct track *track = &movie->tracks[movie->ntracks];
    struct track_info info;

    rb->memset(track, 0, sizeof(*track));
    rb->memset(&info, 0, sizeof(info));
    track->is_default = true;
    info.enabled = true;
    movie->mkv.prefix_len[movie->ntracks] = 0;
    const uint64_t type = parse_track_fields(movie, entry, &info);
    if (!rb->strcmp(track->lang, "und"))
        track->lang[0] = '\0';
    if (type == TRACK_VIDEO_TYPE)
        track->type = TRACK_VIDEO;
    else if (type == TRACK_AUDIO_TYPE)
        track->type = TRACK_AUDIO;
    else if (type == TRACK_TEXT_TYPE)
        track->type = TRACK_TEXT;
    else
        return;     /* buttons, logos and such */
    set_codec(track, &info);
    if (track->type == TRACK_VIDEO && (movie->video < 0 ||
        (track->supported && !movie->tracks[movie->video].supported)))
        take_video(movie, &info);
    movie->ntracks++;
}

/* A cue of the video's: its time and its cluster, as the file has them */
static bool parse_cue(const struct element *point, uint16_t video_number,
                      uint64_t *time, uint64_t *cluster)
{
    struct element part, field;
    bool video = false;

    *time = *cluster = 0;
    FOR_CHILDREN(point, part)
    {
        if (part.id == ID_CUETIME)
            *time = read_uint(&part);
        if (part.id != ID_CUETRACKPOSITIONS)
            continue;
        FOR_CHILDREN(&part, field)
        {
            if (field.id == ID_CUETRACK)
                video = read_uint(&field) == video_number;
            else if (field.id == ID_CUECLUSTERPOSITION)
                *cluster = read_uint(&field);
        }
    }
    return video;
}

static void parse_cues(struct movie *movie, uint32_t pos)
{
    struct mkv_info *mkv = &movie->mkv;
    const uint16_t video_number = movie->tracks[movie->video].id;
    struct element cues, point;
    uint32_t count = 0;

    mkv->cues = player_alloc(MKV_CUES * sizeof(struct mkv_cue));
    mkv->ncues = 0;
    mkv->cue_step = 1;
    if (!mkv->cues || !element_at(pos, mkv->segment_end, &cues) ||
        cues.id != ID_CUES)
        return;
    FOR_CHILDREN(&cues, point)
    {
        uint64_t time, cluster;
        if (point.id != ID_CUEPOINT ||
            !parse_cue(&point, video_number, &time, &cluster) ||
            count++ % mkv->cue_step)
            continue;
        if (mkv->ncues == MKV_CUES)
        {
            /* full: every other one goes */
            for (int i = 0; i < MKV_CUES / 2; i++)
                mkv->cues[i] = mkv->cues[2 * i];
            mkv->ncues = MKV_CUES / 2;
            mkv->cue_step *= 2;
            if ((count - 1) % mkv->cue_step)
                continue;
        }
        mkv->cues[mkv->ncues].ms = time * mkv->timescale / 1000000;
        mkv->cues[mkv->ncues].cluster = mkv->segment + cluster;
        mkv->ncues++;
    }
}

static void parse_chapters(struct movie *movie, uint32_t pos)
{
    struct element chapters, edition, atom, field;

    if (!element_at(pos, movie->mkv.segment_end, &chapters) ||
        chapters.id != ID_CHAPTERS)
        return;
    FOR_CHILDREN(&chapters, edition)
    {
        if (edition.id != ID_EDITIONENTRY)
            continue;
        FOR_CHILDREN(&edition, atom)
        {
            if (atom.id != ID_CHAPTERATOM || movie->nchapters == MAX_CHAPTERS)
                continue;
            FOR_CHILDREN(&atom, field)
                if (field.id == ID_CHAPTERTIMESTART)
                    movie->chapters[movie->nchapters++] =
                        read_uint(&field) / 1000000;
        }
        break;      /* the first edition only */
    }
}

/* The parts of a segment that are read, each at its place or 0 */
enum { PART_INFO, PART_TRACKS, PART_CUES, PART_CHAPTERS, PARTS };
static const uint32_t part_ids[PARTS] = {
    ID_INFO, ID_TRACKS, ID_CUES, ID_CHAPTERS
};

static void parse_seekhead(const struct element *seekhead, uint32_t segment,
                           uint32_t *parts)
{
    struct element seek, field;

    FOR_CHILDREN(seekhead, seek)
    {
        if (seek.id != ID_SEEK)
            continue;
        uint32_t id = 0, where = 0;
        FOR_CHILDREN(&seek, field)
        {
            if (field.id == ID_SEEKID)
                id = read_uint(&field);
            else if (field.id == ID_SEEKPOSITION)
                where = read_uint(&field);
        }
        for (int i = 0; i < PARTS; i++)
            if (id == part_ids[i] && !parts[i])
                parts[i] = segment + where;
    }
}

/* The top level up to the first cluster; what comes after that, the seek
 * head tells */
static void find_parts(struct mkv_info *mkv, uint32_t *parts)
{
    struct element element;

    for (uint32_t pos = mkv->segment;
         !mkv->clusters && element_at(pos, mkv->segment_end, &element);
         pos = element.end)
    {
        for (int i = 0; i < PARTS; i++)
            if (element.id == part_ids[i])
                parts[i] = pos;
        if (element.id == ID_CLUSTER)
            mkv->clusters = pos;
        else if (element.id == ID_SEEKHEAD)
            parse_seekhead(&element, mkv->segment, parts);
        if (element.end == mkv->segment_end)
            break;
    }
}

/* The info and the tracks */
static void parse_headers(struct movie *movie, const uint32_t *parts)
{
    struct mkv_info *mkv = &movie->mkv;
    struct element part, field;
    uint64_t duration = 0;

    for (int i = PART_INFO; i <= PART_TRACKS; i++)
    {
        if (!parts[i] || !element_at(parts[i], mkv->segment_end, &part) ||
            part.id != part_ids[i])
            continue;
        FOR_CHILDREN(&part, field)
        {
            if (field.id == ID_TIMESTAMPSCALE)
                mkv->timescale = MAX(read_uint(&field), 1);
            else if (field.id == ID_DURATION)
                duration = read_float(&field);
            else if (field.id == ID_TITLE)
                read_string(&field, movie->title, sizeof(movie->title));
            else if (field.id == ID_TRACKENTRY && movie->ntracks < MAX_TRACKS)
                parse_track(movie, &field);
        }
    }
    movie->duration = duration * mkv->timescale / 1000000;
}

static int mkv_open(struct movie *movie, int fd)
{
    struct mkv_info *mkv = &movie->mkv;
    struct element head, segment, field;
    char doctype[12] = "matroska";
    uint32_t parts[PARTS] = { 0 };

    rd_fd = fd;
    if (!element_at(0, movie->file_size, &head) || head.id != ID_EBML)
        return DEMUX_ERR_FORMAT;
    FOR_CHILDREN(&head, field)
        if (field.id == ID_DOCTYPE)
            read_string(&field, doctype, sizeof(doctype));
    movie->format = !rb->strcmp(doctype, "webm") ? "WebM" : "Matroska";
    if (!element_at(head.end, movie->file_size, &segment) ||
        segment.id != ID_SEGMENT)
        return DEMUX_ERR_FORMAT;
    mkv->segment = segment.data;
    mkv->segment_end = segment.end;
    mkv->timescale = 1000000;
    mkv->clusters = 0;
    find_parts(mkv, parts);
    if (!mkv->clusters)
        return DEMUX_ERR_FORMAT;

    movie->video = -1;
    parse_headers(movie, parts);
    if (movie->video < 0)
        return DEMUX_ERR_NO_VIDEO;
    if (!movie->tracks[movie->video].supported)
        return DEMUX_ERR_VCODEC;
    if (parts[PART_CHAPTERS])
        parse_chapters(movie, parts[PART_CHAPTERS]);
    if (parts[PART_CUES])
        parse_cues(movie, parts[PART_CUES]);
    movie->pts = true;
    return DEMUX_OK;
}

static void mkv_stream_init(struct movie *movie, struct stream *stream)
{
    struct mkv_cursor *cursor = &stream->mkv;

    cursor->number = movie->tracks[stream->track].id;
    cursor->pos = cursor->cur = movie->mkv.clusters;
    cursor->cluster_end = 0;
    cursor->cluster_time = 0;
}

/* ---- packets ---- */

/* Past a laced block's frame sizes: the frames go on as one packet */
static int lace_header(const uint8_t *header, int avail, int lacing)
{
    int pos = 1, frames = header[0] + 1;
    uint64_t value;

    if (lacing == 1)        /* Xiph: sizes in 255s */
    {
        for (int frame = 0; frame < frames - 1; frame++)
        {
            while (pos < avail && header[pos] == 255)
                pos++;
            pos++;
        }
    }
    else if (lacing == 3)   /* EBML: a size, then differences */
    {
        for (int frame = 0; frame < frames - 1 && pos < avail; frame++)
        {
            int len = vint(header + pos, avail - pos, &value);
            if (!len)
                return -1;
            pos += len;
        }
    }
    return pos <= avail ? pos : -1;
}

/* To the next element in a cluster. Returns false at the end. */
static bool next_element(const struct mkv_info *mkv, struct stream *stream,
                         struct element *element)
{
    struct mkv_cursor *cursor = &stream->mkv;

    for (;;)
    {
        if (stream->limit && cursor->pos >= stream->limit)
            return false;
        if (cursor->pos >= cursor->cluster_end)
        {
            /* between clusters */
            if (!element_at(cursor->pos, mkv->segment_end, element))
                return false;
            if (element->id == ID_CLUSTER)
            {
                cursor->cluster_end = element->end;
                cursor->cluster_time = 0;
                cursor->pos = element->data;
            }
            else
                cursor->pos = element->end;
        }
        else if (!element_at(cursor->pos, cursor->cluster_end, element))
            cursor->pos = cursor->cluster_end;
        else if (element->id == ID_CLUSTER)
            /* the one before was of unknown size */
            cursor->cluster_end = cursor->pos;
        else
        {
            cursor->cur = cursor->pos;
            cursor->pos = element->end;
            return true;
        }
    }
}

/* The block in a block group (id 0 if there is none), how long it shows and
 * whether it is a keyframe */
static struct element parse_group(const struct element *group,
                                  uint64_t *duration, bool *key)
{
    struct element block = *group, field;

    block.id = 0;
    FOR_CHILDREN(group, field)
    {
        if (field.id == ID_BLOCK)
            block = field;
        else if (field.id == ID_BLOCKDURATION)
            *duration = read_uint(&field);
        else if (field.id == ID_REFERENCEBLOCK)
            *key = false;
    }
    return block;
}

struct block_header {
    int16_t time;               /* from the cluster's */
    uint8_t flags;
    uint32_t data;              /* what follows it, in the file */
};

/* Returns false if the block is another track's, or damaged */
static bool parse_block(const struct element *block, uint16_t track_number,
                        struct block_header *header)
{
    const uint32_t avail = MIN(block->end - block->data, 64u);
    const uint8_t *bytes = avail >= 4 ? peek(block->data, avail) : NULL;
    uint64_t number;
    const int len = bytes ? vint(bytes, avail, &number) : 0;

    if (!len || number != track_number || (uint32_t)len + 3 > avail)
        return false;
    header->time = (bytes[len] << 8) | bytes[len + 1];
    header->flags = bytes[len + 2];
    header->data = block->data + len + 3;
    const int lacing = (header->flags >> 1) & 3;
    if (lacing)
    {
        const int sizes = lace_header(bytes + len + 3, avail - len - 3,
                                      lacing);
        if (sizes < 0 || header->data + sizes > block->end)
            return false;
        header->data += sizes;
    }
    return true;
}

static bool mkv_next(struct movie *movie, struct stream *stream,
                     struct packet *packet)
{
    const struct mkv_info *mkv = &movie->mkv;
    struct mkv_cursor *cursor = &stream->mkv;
    struct element element;

    rd_fd = stream->fd;
    stream->left = stream->prefix_left = 0;
    while (next_element(mkv, stream, &element))
    {
        struct element block = element;
        struct block_header header;
        uint64_t duration = 0;
        bool key = true;

        if (element.id == ID_TIMESTAMP)
        {
            cursor->cluster_time = read_uint(&element);
            continue;
        }
        if (element.id == ID_BLOCKGROUP)
            block = parse_group(&element, &duration, &key);
        else if (element.id != ID_SIMPLEBLOCK)
            continue;
        if (!block.id || !parse_block(&block, cursor->number, &header))
            continue;
        if (element.id == ID_SIMPLEBLOCK)
            key = header.flags & 0x80;

        const int64_t time = cursor->cluster_time + header.time;
        packet->ms = time > 0 ? (uint64_t)time * mkv->timescale / 1000000 : 0;
        packet->dur_ms = duration * mkv->timescale / 1000000;
        packet->key = key;
        stream->prefix = mkv->prefix[stream->track];
        stream->prefix_left = mkv->prefix_len[stream->track];
        packet->size = block.end - header.data + stream->prefix_left;
        stream->left = packet->size;
        rb->lseek(stream->fd, header.data, SEEK_SET);
        return true;
    }
    return false;
}

/* ---- seeking ---- */

static void cursor_at(struct stream *stream, uint32_t cluster)
{
    stream->mkv.pos = stream->mkv.cur = cluster;
    stream->mkv.cluster_end = 0;
    stream->left = stream->prefix_left = 0;
}

/* The cluster at pos (or the next one after it): its time */
static bool cluster_at(struct movie *movie, uint32_t *pos, uint32_t *end,
                       int64_t *time)
{
    struct element element, child;

    while (element_at(*pos, movie->mkv.segment_end, &element))
    {
        if (element.id != ID_CLUSTER)
        {
            *pos = element.end;
            continue;
        }
        *end = element.end;
        *time = 0;
        FOR_CHILDREN(&element, child)
        {
            if (child.id == ID_TIMESTAMP)
                *time = read_uint(&child);
            if (child.id == ID_TIMESTAMP || child.id == ID_SIMPLEBLOCK ||
                child.id == ID_BLOCKGROUP)
                break;
        }
        return true;
    }
    return false;
}

/* stream on the last packet of its track at or before ms (keyframes only if
 * key) from the cluster at pos on; false if there is none before ms */
static bool walk(struct movie *movie, struct stream *stream, uint32_t pos,
                 uint32_t ms, bool key)
{
    struct stream ahead = *stream;
    struct mkv_cursor found;
    struct packet packet;
    bool any = false;

    ahead.limit = 0;
    cursor_at(&ahead, pos);
    while (mkv_next(movie, &ahead, &packet) && packet.ms <= ms)
    {
        if (key && !packet.key)
            continue;
        found = ahead.mkv;
        any = true;
    }
    if (!any)
        return false;
    stream->mkv = found;
    stream->mkv.pos = found.cur;
    stream->left = stream->prefix_left = 0;
    return true;
}

#define CLUSTERS_BACK   4       /* a keyframe is looked for this far back */

/* The clusters that start by ms, from the last cue before it on: the last
 * CLUSTERS_BACK in ring. Returns how many there were. */
static int clusters_before(struct movie *movie, uint32_t ms, uint32_t *ring)
{
    const struct mkv_info *mkv = &movie->mkv;
    const int64_t target = (uint64_t)ms * 1000000 / mkv->timescale;
    uint32_t pos = mkv->clusters, end;
    int64_t time;
    int count = 0;

    for (int i = 0; i < mkv->ncues && mkv->cues[i].ms <= ms; i++)
        pos = mkv->cues[i].cluster;
    while (cluster_at(movie, &pos, &end, &time) && (time <= target || !count))
    {
        ring[count++ % CLUSTERS_BACK] = pos;
        pos = end;
    }
    return count;
}

/* The video on its keyframe before ms: in the last of those clusters, else
 * one before. Returns the cluster. */
static uint32_t seek_video(struct movie *movie, struct stream *video,
                           uint32_t ms, const uint32_t *ring, int count,
                           uint32_t *at)
{
    uint32_t cluster = 0;

    for (int back = 0; back < MIN(count, CLUSTERS_BACK); back++)
    {
        cluster = ring[(count - 1 - back) % CLUSTERS_BACK];
        if (walk(movie, video, cluster, ms, true))
        {
            struct stream ahead = *video;
            struct packet packet;
            if (mkv_next(movie, &ahead, &packet))
                *at = packet.ms;
            return cluster;
        }
    }
    cursor_at(video, cluster);  /* none before: the first one after */
    return cluster;
}

static bool mkv_seek(struct movie *movie, struct stream *video,
                     struct stream *audio, struct stream *text, uint32_t ms,
                     uint32_t *at)
{
    uint32_t ring[CLUSTERS_BACK];

    rd_fd = (video ? video : audio ? audio : text)->fd;
    const int count = clusters_before(movie, ms, ring);
    if (!count)
        return false;

    uint32_t cluster = ring[(count - 1) % CLUSTERS_BACK];
    *at = ms;
    if (video)
        cluster = seek_video(movie, video, ms, ring, count, at);
    if (audio && !walk(movie, audio, cluster, ms, false))
        cursor_at(audio, cluster);
    if (text)
        cursor_at(text, cluster);
    return true;
}

static uint32_t mkv_tell(const struct stream *stream)
{
    return stream->mkv.pos;
}

const struct demux_ops mkv_ops = {
    .open = mkv_open,
    .stream_init = mkv_stream_init,
    .next = mkv_next,
    .seek = mkv_seek,
    .tell = mkv_tell,
};
