/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "songs.h"

void put_byte(struct song_file *file, int value)
{
    file->bytes[file->size++] = value;
}

void put_text(struct song_file *file, const char *text, int size)
{
    int length = strlen(text);

    for (int i = 0; i < size; i++)
        put_byte(file, i < length ? text[i] : 0);
}

void put_big(struct song_file *file, uint32_t value, int bytes)
{
    while (bytes--)
        put_byte(file, value >> 8 * bytes & 0xff);
}

void put_little(struct song_file *file, uint32_t value, int bytes)
{
    for (; bytes--; value >>= 8)
        put_byte(file, value & 0xff);
}

/* ---- MIDI ---- */

static int track_start;

void midi_begin(struct song_file *file, int tracks, int division)
{
    file->size = 0;
    put_text(file, "MThd", 4);
    put_big(file, 6, 4);
    put_big(file, 1, 2);
    put_big(file, tracks, 2);
    put_big(file, division, 2);
}

void midi_track(struct song_file *file)
{
    put_text(file, "MTrk", 4);
    put_big(file, 0, 4);
    track_start = file->size;
}

static void put_ticks(struct song_file *file, int ticks)
{
    for (int shift = 21; shift > 0; shift -= 7)
        if (ticks >> shift)
            put_byte(file, 0x80 | (ticks >> shift & 0x7f));
    put_byte(file, ticks & 0x7f);
}

void midi_event(struct song_file *file, int ticks, int status, int data1,
                int data2)
{
    put_ticks(file, ticks);
    put_byte(file, status);
    if (data1 >= 0)
        put_byte(file, data1);
    if (data2 >= 0)
        put_byte(file, data2);
}

void midi_tempo(struct song_file *file, int ticks, int microseconds)
{
    midi_event(file, ticks, 0xff, 0x51, 3);
    put_big(file, microseconds, 3);
}

void midi_text(struct song_file *file, int ticks, int kind, const char *text)
{
    midi_event(file, ticks, 0xff, kind, strlen(text));
    put_text(file, text, strlen(text));
}

void midi_end_track(struct song_file *file)
{
    int end;

    midi_event(file, 0, 0xff, 0x2f, 0);
    end = file->size;
    file->size = track_start - 4;
    put_big(file, end - track_start, 4);
    file->size = end;
}

/* ---- ProTracker ---- */

#define MOD_PATTERNS    1084            /* where they begin */
#define PATTERN_BYTES   (MOD_ROWS * 4 * 4)
#define SAMPLE_WORDS    64

static void put_sample_header(struct song_file *file, const char *name,
                              int words)
{
    put_text(file, name, 22);
    put_big(file, words, 2);
    put_byte(file, 0);                  /* tuning */
    put_byte(file, words ? 64 : 0);     /* volume */
    put_big(file, 0, 2);                /* the loop */
    put_big(file, words ? words : 1, 2);
}

void mod_begin(struct song_file *file, const char *title,
               const uint8_t *order, int positions)
{
    int patterns = 0;

    file->size = 0;
    put_text(file, title, 20);
    put_sample_header(file, "square", SAMPLE_WORDS);
    for (int i = 1; i < 31; i++)
        put_sample_header(file, "", 0);
    put_byte(file, positions);
    put_byte(file, 127);
    for (int i = 0; i < 128; i++) {
        put_byte(file, i < positions ? order[i] : 0);
        patterns = MAX(patterns, i < positions ? order[i] + 1 : 0);
    }
    put_text(file, "M.K.", 4);
    for (int i = 0; i < patterns * PATTERN_BYTES; i++)
        put_byte(file, 0);
    for (int i = 0; i < 2 * SAMPLE_WORDS; i++)
        put_byte(file, i / 32 % 2 ? 100 : -100);
}

void mod_cell(struct song_file *file, int pattern, int row, int channel,
              int period, int effect)
{
    int size = file->size;

    file->size = MOD_PATTERNS + pattern * PATTERN_BYTES + row * 16 +
                 channel * 4;
    put_big(file, period, 2);
    put_big(file, (period ? 1 : 0) << 12 | effect, 2);
    file->size = size;
}

/* ---- the trackers after it: a pattern and a sample each ---- */

static void put_zeros(struct song_file *file, int count)
{
    put_text(file, "", count);
}

static void put_wave(struct song_file *file, int size)
{
    for (int i = 0; i < size; i++)
        put_byte(file, i & 32 ? 90 : -90);
}

static void go_on_at(struct song_file *file, int place)
{
    while (file->size < place)
        put_byte(file, 0);
}

#define SAMPLE_BYTES 256

void s3m_song(struct song_file *file)
{
    static const uint8_t cells[] = {        /* channel, note, sample, effect */
        0x20, 0x40, 1, 0x80, 1, 6, 0, 0xa1, 0x43, 1, 20, 0x80, 0xb2, 0,
    };

    file->size = 0;
    put_text(file, "Title", 28);
    put_big(file, 0x1a100000, 4);
    put_little(file, 2, 2);                /* positions, samples, patterns */
    put_little(file, 1, 2);
    put_little(file, 1, 2);
    put_little(file, 0, 2);
    put_little(file, 0x1320, 2);
    put_little(file, 2, 2);
    put_text(file, "SCRM", 4);
    put_big(file, 0x40067db0, 4);          /* volume, speed, tempo */
    put_zeros(file, 12);
    for (int i = 0; i < 32; i++)
        put_byte(file, i < 4 ? i : 255);
    put_big(file, 0x00ff, 2);              /* the order */
    put_little(file, 0x80 / 16, 2);        /* where the two are, by 16 */
    put_little(file, 0xe0 / 16, 2);
    go_on_at(file, 0x80);
    put_byte(file, 1);
    put_text(file, "SAMPLE", 12);
    put_byte(file, 0);
    put_little(file, 0x180 / 16, 2);
    put_little(file, SAMPLE_BYTES, 4);
    put_little(file, 0, 4);
    put_little(file, SAMPLE_BYTES, 4);
    put_little(file, 0x01000040, 4);       /* volume; it repeats */
    put_little(file, 8363, 4);
    put_zeros(file, 12);
    put_text(file, "A sample", 28);
    put_text(file, "SCRS", 4);
    go_on_at(file, 0xe0);
    put_little(file, sizeof(cells) + 64, 2);
    for (size_t i = 0; i < sizeof(cells); i++)
        put_byte(file, cells[i]);
    go_on_at(file, 0x180);
    put_wave(file, SAMPLE_BYTES);
}

void xm_song(struct song_file *file)
{
    file->size = 0;
    put_text(file, "Extended Module: Title", 37);
    put_byte(file, 0x1a);
    put_text(file, "FastTracker v2.00", 20);
    put_little(file, 0x104, 2);
    put_little(file, 276, 4);
    put_little(file, 1, 2);                /* positions */
    put_little(file, 0, 2);
    put_little(file, 2, 2);                /* channels */
    put_little(file, 1, 2);
    put_little(file, 1, 2);
    put_little(file, 1, 2);
    put_little(file, 6, 2);
    put_little(file, 125, 2);
    put_zeros(file, 256);
    put_little(file, 9, 4);                /* a pattern of 4 rows */
    put_byte(file, 0);
    put_little(file, 4, 2);
    put_little(file, 16, 2);
    put_text(file, "\x31\x01\x40\x0f\x03\x80\x80\x80", 8);
    put_text(file, "\x83\x35\x01\x80\x98\x0e\x62\x80", 8);
    put_little(file, 263, 4);              /* an instrument */
    put_text(file, "Instrument", 22);
    put_byte(file, 0);
    put_little(file, 1, 2);
    put_little(file, 40, 4);
    put_zeros(file, 263 - 33);
    put_little(file, SAMPLE_BYTES, 4);
    put_little(file, 0, 4);
    put_little(file, SAMPLE_BYTES, 4);
    put_big(file, 0x40000180, 4);          /* volume, tuning, repeats */
    put_big(file, 0, 2);
    put_text(file, "A sample", 22);
    put_wave(file, SAMPLE_BYTES);
}

void it_song(struct song_file *file)
{
    file->size = 0;
    put_text(file, "IMPM", 4);
    put_text(file, "Title", 26);
    put_little(file, 0x1004, 2);
    put_little(file, 2, 2);                /* positions */
    put_little(file, 0, 2);
    put_little(file, 1, 2);                /* samples */
    put_little(file, 1, 2);                /* patterns */
    put_little(file, 0x0214, 2);
    put_little(file, 0x0200, 2);
    put_little(file, 9, 4);
    put_big(file, 0x8030067d, 4);
    put_little(file, 0x80, 4);
    put_zeros(file, 8);
    for (int i = 0; i < 128; i++)
        put_byte(file, i < 64 ? 32 : 64);
    put_big(file, 0x00ff, 2);
    put_little(file, 0x100, 4);
    put_little(file, 0x160, 4);
    go_on_at(file, 0x100);
    put_text(file, "IMPS", 4);
    put_text(file, "SAMPLE", 13);
    put_big(file, 0x401140, 3);
    put_text(file, "A sample", 26);
    put_little(file, 0x2001, 2);
    put_little(file, SAMPLE_BYTES, 4);
    put_little(file, 0, 4);
    put_little(file, SAMPLE_BYTES, 4);
    put_little(file, 8363, 4);
    put_zeros(file, 8);
    put_little(file, 0x180, 4);
    go_on_at(file, 0x160);
    put_little(file, 14, 2);
    put_little(file, 4, 2);                /* rows */
    put_zeros(file, 4);
    put_text(file, "\x81\x0f\x3c\x01\x40\x01\x03\x00", 8);
    put_text(file, "\x82\x03\x40\x01\x00\x00", 6);
    go_on_at(file, 0x180);
    put_wave(file, SAMPLE_BYTES);
}

/* ---- a package of Unreal ---- */

#define PACKAGE_NAMES   64
#define PACKAGE_EXPORTS 80
#define PACKAGE_DATA    128

/* Unreal's short form for numbers, always of two bytes */
static void put_index(struct song_file *file, int value)
{
    put_byte(file, 0x40 | (value & 0x3f));
    put_byte(file, value >> 6);
}

void pack_song(struct song_file *file, const char *kind)
{
    static struct song_file song;

    song = *file;
    file->size = 0;
    put_big(file, 0xc1832a9e, 4);
    put_little(file, 61, 4);                /* version */
    put_little(file, 0, 4);
    put_little(file, 1, 4);
    put_little(file, PACKAGE_NAMES, 4);
    put_little(file, 1, 4);
    put_little(file, PACKAGE_EXPORTS, 4);
    put_little(file, 0, 4);
    put_little(file, PACKAGE_EXPORTS, 4);   /* imports: none */
    go_on_at(file, PACKAGE_NAMES);
    put_text(file, kind, strlen(kind) + 1);
    go_on_at(file, PACKAGE_EXPORTS);
    put_zeros(file, 2 + 4 + 1 + 4);
    put_index(file, song.size + 4);
    put_index(file, PACKAGE_DATA);
    go_on_at(file, PACKAGE_DATA);
    put_zeros(file, 2);                     /* no properties; name 0 */
    put_index(file, song.size);
    for (int i = 0; i < song.size; i++)
        put_byte(file, song.bytes[i]);
}
