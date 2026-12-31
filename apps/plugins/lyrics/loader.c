/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "loader.h"
#include "line_builder.h"
#include "options.h"
#include "rbunicode.h"
#include "tag_lyrics.h"
#include "lib/ui/ui.h"
#include "lib/ui/ui_files.h"

/* what most old files without a mark are in, with its quotes */
#define USUAL_CODEPAGE WIN_1252

struct lyrics lyrics;
struct source lyrics_source;

static struct { void *start; size_t size; } memory;
static enum loading state = LOADING_FOUND_NOTHING;
static bool is_file_known;              /* else the finder looks for it */
/* only while something is looked for, read or written */
static union work {
    char finder[FINDER_MEMORY];
    struct {
        struct text_reader reader;
        struct line_builder builder;
    };
} *work;

size_t loader_work_memory(void)
{
    return sizeof(union work);
}

void loader_init(void *start, size_t size, void *work_memory)
{
    work = work_memory;
    builder = &work->builder;
    memory.start = start;
    memory.size = size;
    lyrics_clear(&lyrics, start, size);
}

void *loader_memory(size_t *size)
{
    *size = memory.size;
    return memory.start;
}

enum loading loader_state(void)
{
    return state;
}

static bool skips_words;                /* they didn't all fit */

static void clear(void)
{
    lyrics_clear(&lyrics, memory.start, memory.size);
    lyrics.skips_words = skips_words;
}

static void start(void)
{
    skips_words = false;
    clear();
    rb->strcpy(lyrics_source.title, song.title);
    rb->strcpy(lyrics_source.artist, song.artist);
    state = LOADING;
}

void loader_start(void)
{
    is_file_known = false;
    finder_start(work->finder, song.path, song.title);
    start();
}

void loader_start_file(const char *path)
{
    rb->strlcpy(lyrics_source.path, path, sizeof(lyrics_source.path));
    is_file_known = true;
    start();
}

void loader_reload(void)
{
    if (is_file_known)
        start();
    else
        loader_start();
}

/* ---- the player's side of the parsers ---- */

static int read_file(void *context, void *buffer, int size)
{
    rb->yield();
    return rb->read(*(int *)context, buffer, size);
}

static bool skip_in_file(void *context, int32_t bytes)
{
    return rb->lseek(*(int *)context, bytes, SEEK_CUR) >= 0;
}

struct text_input file_input(int *file)
{
    return (struct text_input){ read_file, file };
}

/* The codepage to take for text that isn't UTF-8 */
static int codepage(void)
{
    if (options.encoding >= 0)
        return options.encoding;
    return rb->global_settings->default_codepage == UTF_8 ? USUAL_CODEPAGE
                                                             : -1;
}

/* The core doesn't look how much room there is: it writes at most three
 * bytes for one */
static int decode_codepage(const char *bytes, int length, char *utf8,
                           int size)
{
    char *end = utf8;

    length = MIN(length, size / 3);
    if (length > 0)
        end = rb->iso_decode(bytes, utf8, codepage(), length);
    return end - utf8;
}

static enum text_encoding unmarked_encoding(void)
{
    return options.encoding >= 0 ? TEXT_CODEPAGE : TEXT_UNMARKED;
}

struct text_reader *loader_open_text(int file)
{
    static int open_file;

    open_file = file;
    rb->lseek(file, 0, SEEK_SET);
    text_reader_open(&work->reader, file_input(&open_file),
                     lyrics_source.type == FILE_LRC8 && !lyrics_source.is_tag
                     ? TEXT_UTF8 : unmarked_encoding(), decode_codepage);
    return &work->reader;
}

/* ---- reading ---- */

static void read_as(int file, enum text_format format)
{
    clear();
    parse_text(&lyrics, loader_open_text(file), format);
    lyrics_source.format = format;
}

/* A .txt may hold stamps after all, and a .lrc none */
static void read_lyrics_file(void)
{
    int file;

    lyrics_source.is_tag = false;
    lyrics_source.type = file_type_of(lyrics_source.path);
    if (ui_file_try_recover(lyrics_source.path) == UI_FILE_INCOMPLETE)
        return;                         /* it may be incomplete */
    file = rb->open(lyrics_source.path, O_RDONLY);
    if (file < 0)
        return;
    read_as(file, lyrics_source.type == FILE_SNC ? FORMAT_SNC : FORMAT_LRC);
    if (lyrics.count == 0)
        read_as(file, FORMAT_PLAIN);
    rb->close(file);
}

/* How long a frame of an MPEG file plays, for tags that count in those */
static int frame_microseconds(void)
{
    const struct mp3entry *entry = rb->audio_current_track();
    int frequency = entry && entry->frequency > 1000 ? entry->frequency
                                                     : 44100;
    int samples = frequency < 32000 ? 576 : 1152;

    return samples * 1000 / (frequency / 1000);
}

static void read_tag(void)
{
    int file = rb->open(song.path, O_RDONLY);
    struct tag_file tag = { file_input(&file), skip_in_file };
    struct tag_reading reading = {
        .encoding = unmarked_encoding(), .decoder = decode_codepage,
        .frame_microseconds = frame_microseconds(),
    };

    if (file < 0)
        return;
    lyrics_source.is_tag = true;
    rb->strcpy(lyrics_source.path, song.path);
    for (int look = 0; look < TAG_LOOKS && lyrics.count == 0; look++) {
        rb->lseek(file, 0, SEEK_SET);
        clear();
        tag_lyrics_read(&lyrics, &work->reader, &tag, look, &reading);
    }
    rb->close(file);
}

static void read_all(bool has_file)
{
    clear();
    if (has_file)
        read_lyrics_file();
    if (lyrics.count == 0 && !is_file_known && options.read_tags)
        read_tag();
}

static void finish(void)
{
    state = lyrics_next_sung(&lyrics, -1, 1) >= 0 ? LOADING_DONE
                                                    : LOADING_FOUND_NOTHING;
    ui_log("loaded %d lines, timed %d, full %d, from %s%s", lyrics.count,
           lyrics.is_timed, lyrics.is_full, lyrics_source.path,
           lyrics_source.is_tag ? " (tag)" : "");
}

bool loader_step(void)
{
    enum finding finding = FINDING_FOUND;

    if (state != LOADING)
        return false;
    if (!is_file_known) {
        finding = finder_step();
        if (finding == FINDING_ON)
            return false;
        if (finding == FINDING_FOUND)
            rb->strlcpy(lyrics_source.path, finder_file(),
                        sizeof(lyrics_source.path));
    }
    read_all(finding == FINDING_FOUND);
    if (lyrics.is_full) {
        /* the end of the song matters more than each word's time */
        skips_words = true;
        read_all(finding == FINDING_FOUND);
    }
    finish();
    return true;
}
