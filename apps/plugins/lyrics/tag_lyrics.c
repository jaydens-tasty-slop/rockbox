/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "line_builder.h"
#include "parse.h"
#include "tag_lyrics.h"

#define TAG_HEADER      10

enum { TAG_UNSYNCHRONIZED = 0x80, TAG_EXTENDED = 0x40 };

/* ---- the bytes of the tag, or of a frame in it ---- */

/* A stream reads from the file, or a frame's from the tag's.
 *
 * An "unsynchronized" tag has a 0 put in after every 0xFF, which reading
 * takes out again. Lengths count what is left then, except a frame's in
 * version 2.4. */
struct tag_stream {
    struct tag_file source;
    int32_t remaining;              /* bytes of the source */
    bool is_unsynchronized;
    bool after_ff;
};

static int remove_added_zeros(struct tag_stream *stream, unsigned char *bytes,
                              int count)
{
    int kept = 0;

    for (int i = 0; i < count; i++) {
        bool was_added = stream->after_ff && bytes[i] == 0;
        stream->after_ff = bytes[i] == 0xFF;
        if (!was_added)
            bytes[kept++] = bytes[i];
    }
    return kept;
}

static int stream_read(void *context, void *buffer, int size)
{
    struct tag_stream *stream = context;
    const struct text_input *input = &stream->source.input;
    int count = 0;

    while (count == 0 && stream->remaining > 0 && size > 0) {
        int wanted = size < stream->remaining ? size : stream->remaining;
        count = input->read(input->context, buffer, wanted);
        if (count <= 0) {
            stream->remaining = 0;
            return 0;
        }
        stream->remaining -= count;
        if (stream->is_unsynchronized)
            count = remove_added_zeros(stream, buffer, count);
    }
    return count;
}

static bool stream_read_all(struct tag_stream *stream, void *buffer, int size)
{
    unsigned char *bytes = buffer;

    while (size > 0) {
        int count = stream_read(stream, bytes, size);
        if (count == 0)
            return false;
        bytes += count;
        size -= count;
    }
    return true;
}

static bool stream_skip(struct tag_stream *stream, int32_t bytes)
{
    unsigned char dropped[64];

    if (!stream->is_unsynchronized) {
        if (bytes > stream->remaining)
            return false;
        stream->remaining -= bytes;
        return stream->source.skip(stream->source.input.context, bytes);
    }
    while (bytes > 0) {
        int part = bytes < (int)sizeof(dropped) ? bytes
                                                : (int)sizeof(dropped);
        if (!stream_read_all(stream, dropped, part))
            return false;
        bytes -= part;
    }
    return true;
}

/* ---- numbers ---- */

static uint32_t big_endian(const unsigned char *bytes, int count)
{
    uint32_t value = 0;

    for (int i = 0; i < count; i++)
        value = value << 8 | bytes[i];
    return value;
}

/* Seven bits in each byte */
static int32_t synchsafe(const unsigned char *bytes)
{
    int32_t value = 0;

    for (int i = 0; i < 4; i++)
        value = value << 7 | (bytes[i] & 0x7F);
    return value;
}

/* ---- the text in a frame ---- */

enum frame_encoding { FRAME_LATIN1, FRAME_UTF16, FRAME_UTF16_BE, FRAME_UTF8 };

static enum text_encoding text_encoding(int frame_encoding,
                                        const struct tag_reading *reading)
{
    switch (frame_encoding) {
    case FRAME_UTF16:    return TEXT_UTF16_LE;
    case FRAME_UTF16_BE: return TEXT_UTF16_BE;
    case FRAME_UTF8:     return TEXT_UTF8;
    default:             return reading->encoding;
    }
}

/* The frame's description of itself, before the text: one byte or two at a
 * time, up to a 0. A byte order mark in it also goes for the text. */
static bool skip_description(struct tag_stream *stream, int frame_encoding,
                             enum text_encoding *encoding)
{
    int width = frame_encoding == FRAME_UTF16 ||
                frame_encoding == FRAME_UTF16_BE ? 2 : 1;
    unsigned char character[2] = { 0, 0 };

    do {
        if (!stream_read_all(stream, character, width))
            return false;
        if (width == 2 && character[0] == 0xFE && character[1] == 0xFF)
            *encoding = TEXT_UTF16_BE;
    } while (character[0] || character[1]);
    return true;
}

static void read_text_frame(struct lyrics *lyrics, struct text_reader *reader,
                            struct tag_stream *frame, enum tag_look look,
                            const struct tag_reading *reading)
{
    unsigned char head[4];              /* encoding, language */
    enum text_encoding encoding;

    if (!stream_read_all(frame, head, sizeof(head)))
        return;
    encoding = text_encoding(head[0], reading);
    if (!skip_description(frame, head[0], &encoding))
        return;
    text_reader_open(reader, (struct text_input){ stream_read, frame },
                     encoding, reading->decoder);
    parse_text(lyrics, reader, look == TAG_TEXT_WITH_STAMPS ? FORMAT_LRC
                                                            : FORMAT_PLAIN);
}

/* ---- a frame with times ---- */

enum { TIME_IN_FRAMES = 1 };
enum { CONTENT_TRANSCRIPTION = 2 };     /* the last that is lyrics; then come
                                         * chords, events and such */

struct timed_entries {
    struct lyrics *lyrics;
    bool lines_are_marked;              /* by a line end; else each entry is
                                         * a line */
    int line_count;
    int32_t line_time;
    bool line_ended;
    bool line_is_open;              /* it can get more words */
};

static bool begin_entry_line(struct timed_entries *entries, int32_t time,
                             const struct text_reader *reader)
{
    bool was_open = entries->line_is_open;

    entries->line_is_open = false;
    if (was_open && !builder_finish(1))
        return false;
    if (entries->line_count == NO_STAMP ||
        !lyrics_add_line(entries->lyrics, time, entries->line_count))
        return false;
    entries->line_count++;
    entries->line_time = time;
    entries->line_is_open = true;
    builder_start(entries->lyrics, reader);
    return true;
}

/* false: there is no room for more */
static bool add_entry(struct timed_entries *entries, int32_t time,
                      const struct text_reader *reader)
{
    const char *text = reader->line;
    int length = reader->length;
    bool starts_line = entries->line_count == 0 || entries->line_ended ||
                       !entries->lines_are_marked;

    if (length > 0 && (text[0] == '\n' || text[0] == '\r'))
        starts_line = true;
    entries->line_ended = length > 1 && (text[length - 1] == '\n' ||
                                         text[length - 1] == '\r');
    if (starts_line && !begin_entry_line(entries, time, reader))
        return false;
    builder_add_word(time - entries->line_time);
    builder_add(text, length);
    return true;
}

static int32_t entry_time(const unsigned char bytes[4], bool in_frames,
                          const struct tag_reading *reading)
{
    const uint32_t most = 1000000000;   /* ms */
    uint32_t time = big_endian(bytes, 4);

    if (in_frames) {
        /* in two parts, for 32 bits to be enough */
        uint32_t frames = time < most / 1000 ? time : most / 1000;
        time = frames * (reading->frame_microseconds / 1000) +
               frames * (reading->frame_microseconds % 1000) / 1000;
    }
    return time < most ? time : most;
}

static void read_timed_frame(struct lyrics *lyrics,
                             struct text_reader *reader,
                             struct tag_stream *frame, enum tag_look look,
                             const struct tag_reading *reading)
{
    unsigned char head[6];      /* encoding, language, time format, content */
    unsigned char time_bytes[4];
    enum text_encoding encoding;
    struct timed_entries entries = {
        .lyrics = lyrics, .lines_are_marked = look == TAG_TIMED_WORDS,
    };

    if (!stream_read_all(frame, head, sizeof(head)) ||
        head[5] > CONTENT_TRANSCRIPTION)
        return;
    encoding = text_encoding(head[0], reading);
    if (!skip_description(frame, head[0], &encoding))
        return;
    text_reader_open(reader, (struct text_input){ stream_read, frame },
                     encoding, reading->decoder);
    while (text_reader_next_string(reader) &&
           text_reader_bytes(reader, time_bytes, sizeof(time_bytes)))
        if (!add_entry(&entries, entry_time(time_bytes,
                                            head[4] == TIME_IN_FRAMES,
                                            reading), reader))
            break;
    if (entries.line_is_open)
        builder_finish(1);
    if (entries.lines_are_marked && entries.line_count < 2)
        lyrics_clear(lyrics, lyrics->memory, lyrics->size);
    else
        lyrics_finish(lyrics, true);
}

/* ---- the tag ---- */

struct frame_header {
    char name[4];
    int32_t size;
    bool is_unsynchronized, is_unreadable;
};

/* What version 2.3 and 2.4 keep between a frame's header and its data */
static bool read_frame_flags(struct tag_stream *tag, int version,
                             const unsigned char *flags,
                             struct frame_header *frame)
{
    /* 2.4: group 40, compressed 08, encrypted 04, unsynchronized 02, length
     * 01. 2.3: compressed 80, encrypted 40, group 20. */
    bool has_group = flags[1] & (version == 4 ? 0x40 : 0x20);
    bool has_length = version == 4 && (flags[1] & 0x01);
    int extra = has_group + 4 * has_length;

    frame->is_unreadable = flags[1] & (version == 4 ? 0x0C : 0xC0);
    frame->is_unsynchronized |= version == 4 && (flags[1] & 0x02);
    if (frame->is_unreadable || extra == 0)
        return true;
    frame->size -= extra;
    return frame->size >= 0 && stream_skip(tag, extra);
}

static bool read_frame_header(struct tag_stream *tag, int version,
                              struct frame_header *frame)
{
    unsigned char bytes[10];
    int name_length = version == 2 ? 3 : 4;

    if (!stream_read_all(tag, bytes, version == 2 ? 6 : 10) || !bytes[0])
        return false;                   /* only padding is left */
    memset(frame->name, 0, sizeof(frame->name));
    memcpy(frame->name, bytes, name_length);
    frame->size = version == 4 ? synchsafe(bytes + name_length)
                : (int32_t)(big_endian(bytes + name_length, name_length) &
                            INT32_MAX);
    frame->is_unreadable = false;
    return version == 2 ||
           read_frame_flags(tag, version, bytes + 8, frame);
}

static bool is_wanted(const struct frame_header *frame, enum tag_look look)
{
    bool wants_times = look == TAG_TIMED_WORDS || look == TAG_TIMED_LINES;
    const char *name = wants_times ? "SYLT" : "USLT";
    const char *old_name = wants_times ? "SLT" : "ULT";

    return !frame->is_unreadable && (!memcmp(frame->name, name, 4) ||
                                     !memcmp(frame->name, old_name, 4));
}

static bool skip_extended_header(struct tag_stream *tag, int version)
{
    unsigned char bytes[4];

    if (!stream_read_all(tag, bytes, sizeof(bytes)))
        return false;
    /* its length counts itself in version 2.4 only */
    int32_t size = version == 4 ? synchsafe(bytes) - 4
                                : (int32_t)(big_endian(bytes, 4) & INT32_MAX);
    return size >= 0 && stream_skip(tag, size);
}

static bool open_tag(struct tag_stream *tag, const struct tag_file *file,
                     int *version, bool *frames_are_unsynchronized)
{
    unsigned char header[TAG_HEADER];
    bool is_unsynchronized;

    *tag = (struct tag_stream){ .source = *file, .remaining = sizeof(header) };
    if (!stream_read_all(tag, header, sizeof(header)) ||
        memcmp(header, "ID3", 3))
        return false;
    *version = header[3];
    if (*version < 2 || *version > 4)
        return false;
    is_unsynchronized = header[5] & TAG_UNSYNCHRONIZED;
    /* up to 2.3 the whole tag is, from 2.4 on each frame by itself */
    tag->is_unsynchronized = is_unsynchronized && *version < 4;
    *frames_are_unsynchronized = is_unsynchronized && *version == 4;
    tag->remaining = synchsafe(header + 6);
    return *version == 2 || !(header[5] & TAG_EXTENDED) ||
           skip_extended_header(tag, *version);
}

static void read_frame(struct lyrics *lyrics, struct text_reader *reader,
                       struct tag_stream *tag,
                       const struct frame_header *header, enum tag_look look,
                       const struct tag_reading *reading)
{
    struct tag_stream frame = {
        .source = { .input = { stream_read, tag } },
        .remaining = header->size,
        .is_unsynchronized = header->is_unsynchronized,
    };

    if (look == TAG_TIMED_WORDS || look == TAG_TIMED_LINES)
        read_timed_frame(lyrics, reader, &frame, look, reading);
    else
        read_text_frame(lyrics, reader, &frame, look, reading);
}

void tag_lyrics_read(struct lyrics *lyrics, struct text_reader *reader,
                     const struct tag_file *file, enum tag_look look,
                     const struct tag_reading *reading)
{
    struct tag_stream tag;
    struct frame_header frame;
    int version;
    bool are_unsynchronized;

    if (!open_tag(&tag, file, &version, &are_unsynchronized))
        return;
    frame.is_unsynchronized = are_unsynchronized;
    while (read_frame_header(&tag, version, &frame)) {
        if (is_wanted(&frame, look)) {
            read_frame(lyrics, reader, &tag, &frame, look, reading);
            return;
        }
        if (!stream_skip(&tag, frame.size))
            return;
        frame.is_unsynchronized = are_unsynchronized;
    }
}
