/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "lyrics.h"

#define MAX_MEMORY      65532       /* what 16 bits reach */

/* A pause this long gets a countdown */
#define BREAK_MIN       4000        /* ms */
/* Where a file doesn't say when a line ends: not before this */
#define LINE_TIME_MIN   4000
#define CHARACTER_TIME  150
/* and as that is a guess, only a long pause is taken for one */
#define GUESSED_BREAK_MIN 8000

void lyrics_clear(struct lyrics *lyrics, void *memory, int size)
{
    memset(lyrics, 0, sizeof(*lyrics));
    lyrics->memory = memory;
    lyrics->size = (size < MAX_MEMORY ? size : MAX_MEMORY) & ~3;
    lyrics->lines = (struct lyric_line *)(lyrics->memory + lyrics->size);
    lyrics->title = lyrics->artist = NO_TEXT;
}

/* ---- reading ---- */

const char *lyrics_text(const struct lyrics *lyrics,
                        const struct lyric_line *line)
{
    return lyrics->memory + line->text;
}

const struct lyric_word *lyrics_words(const struct lyrics *lyrics,
                                      const struct lyric_line *line)
{
    return (const struct lyric_word *)(lyrics->memory + line->words);
}

int lyrics_following(const struct lyrics *lyrics, int line)
{
    do
        line++;
    while (line < lyrics->count && lyrics->lines[line].kind == LINE_SECOND);
    return line;
}

int32_t lyrics_word_end(const struct lyrics *lyrics, int line, int word)
{
    const struct lyric_line *this_line = &lyrics->lines[line];

    if (word + 1 < this_line->word_count)
        return lyrics_words(lyrics, this_line)[word + 1].time;
    line = lyrics_following(lyrics, line);
    if (line < lyrics->count)
        return lyrics->lines[line].time - this_line->time;
    return LINE_TIME_MIN;
}

/* The number of lines whose time has come */
static int lines_started(const struct lyrics *lyrics, int32_t time)
{
    int low = 0, high = lyrics->count;

    while (low < high) {
        int middle = (low + high) / 2;
        if (lyrics->lines[middle].time <= time)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

void lyrics_spread_times(struct lyrics *lyrics, int32_t end)
{
    struct lyric_line *lines = lyrics->lines;
    int32_t before = 0;

    for (int i = 0; i < lyrics->count; i++) {
        int next = i;
        while (next < lyrics->count && lines[next].time == TIME_UNKNOWN)
            next++;
        if (next > i) {
            /* a step of the way; the rest of them divide what is left */
            int32_t after = next < lyrics->count ? lines[next].time : end;
            after = after > before ? after : before;
            lines[i].time = before + (after - before) / (next - i + 1);
        }
        before = lines[i].time;
    }
}

static bool can_be_on(const struct lyric_line *line)
{
    return line->kind == LINE_SUNG || line->kind == LINE_BREAK;
}

static int nearest(const struct lyrics *lyrics, int line, int step)
{
    while (line >= 0 && line < lyrics->count &&
           !can_be_on(&lyrics->lines[line]))
        line += step;
    return line >= 0 && line < lyrics->count ? line : -1;
}

int lyrics_line_at(const struct lyrics *lyrics, int32_t time)
{
    int line = nearest(lyrics, lines_started(lyrics, time) - 1, -1);

    /* the first one shows a little early */
    return line >= 0 ? line : nearest(lyrics, 0, 1);
}

int lyrics_next_sung(const struct lyrics *lyrics, int line, int step)
{
    do
        line += step;
    while (line >= 0 && line < lyrics->count &&
           lyrics->lines[line].kind != LINE_SUNG);
    return line >= 0 && line < lyrics->count ? line : -1;
}

/* ---- building ---- */

static int room_left(const struct lyrics *lyrics)
{
    return (char *)lyrics->lines - (lyrics->memory + lyrics->used);
}

static bool add_line(struct lyrics *lyrics, struct lyric_line line)
{
    if (room_left(lyrics) < (int)sizeof(line)) {
        lyrics->is_full = true;
        return false;
    }
    /* backwards: lyrics_finish() turns them round */
    *--lyrics->lines = line;
    lyrics->count++;
    return true;
}

bool lyrics_add_line(struct lyrics *lyrics, int32_t time, int stamp)
{
    return add_line(lyrics, (struct lyric_line){ .time = time,
                                                 .stamp = stamp });
}

char *lyrics_text_room(struct lyrics *lyrics, int *room)
{
    *room = room_left(lyrics) - 1;              /* its 0 */
    if (*room <= 0) {
        lyrics->is_full = true;
        return NULL;
    }
    return lyrics->memory + lyrics->used;
}

uint16_t lyrics_keep_text(struct lyrics *lyrics, int length)
{
    int start = lyrics->used;

    if (room_left(lyrics) < length + 1) {
        lyrics->is_full = true;
        return NO_TEXT;
    }
    lyrics->memory[start + length] = '\0';
    lyrics->used += length + 1;
    return start;
}

void lyrics_drop_lines(struct lyrics *lyrics, int count)
{
    lyrics->lines += count;
    lyrics->count -= count;
}

/* Returns where they are, or NO_TEXT */
static uint16_t keep_words(struct lyrics *lyrics,
                           const struct lyric_word *words, int count)
{
    int start = (lyrics->used + 3) & ~3;
    int bytes = count * sizeof(*words);

    if (count == 0)
        return 0;
    if (room_left(lyrics) < start - lyrics->used + bytes) {
        lyrics->is_full = true;
        return NO_TEXT;
    }
    memcpy(lyrics->memory + start, words, bytes);
    lyrics->used = start + bytes;
    return start;
}

/* Texts with different sums differ. Lines are often much alike, and
 * comparing each with all before it took half a minute for 2000. */
static uint8_t text_sum(const char *text, int length)
{
    unsigned sum = 0;

    for (int i = 0; i < length; i++)
        sum = sum * 31 + (unsigned char)text[i];
    return sum ^ sum >> 8 ^ sum >> 16;
}

/* A chorus comes again and again: it is kept once. The new lines are the
 * first `count` ones. */
static uint16_t keep_line_text(struct lyrics *lyrics, int count, int length,
                               uint8_t sum)
{
    const char *text = lyrics->memory + lyrics->used;

    for (int i = count; i < lyrics->count; i++) {
        const struct lyric_line *line = &lyrics->lines[i];
        if (line->length == length && line->rows == sum &&
            !memcmp(lyrics_text(lyrics, line), text, length))
            return line->text;
    }
    return lyrics_keep_text(lyrics, length);
}

bool lyrics_set_text(struct lyrics *lyrics, int count, int length,
                     const struct lyric_word *words, int word_count)
{
    uint8_t sum = text_sum(lyrics->memory + lyrics->used, length);
    uint16_t text = keep_line_text(lyrics, count, length, sum);
    uint16_t word_start = NO_TEXT;

    if (lyrics->skips_words)
        word_count = 0;
    if (text != NO_TEXT)
        word_start = keep_words(lyrics, words, word_count);
    if (word_start == NO_TEXT) {
        lyrics_drop_lines(lyrics, count);
        return false;
    }
    for (int i = 0; i < count; i++) {
        struct lyric_line *line = &lyrics->lines[i];
        line->text = text;
        line->length = length;
        line->rows = sum;
        line->words = word_start;
        line->word_count = word_count;
        line->kind = length > 0 ? LINE_SUNG : LINE_BLANK;
    }
    return true;
}

/* ---- all are read ---- */

static void reverse(struct lyric_line *lines, int count)
{
    for (int i = 0; i < count / 2; i++) {
        struct lyric_line line = lines[i];
        lines[i] = lines[count - 1 - i];
        lines[count - 1 - i] = line;
    }
}

/* By time; at the same time, as the file has them */
static bool comes_before(const struct lyric_line *a,
                         const struct lyric_line *b)
{
    return a->time != b->time ? a->time < b->time : a->stamp < b->stamp;
}

/* Move the line at `i` down to its place among those `gap` apart */
static void sink(struct lyric_line *lines, int i, int gap)
{
    struct lyric_line line = lines[i];

    for (; i >= gap && comes_before(&line, &lines[i - gap]); i -= gap)
        lines[i] = lines[i - gap];
    lines[i] = line;
}

/* Shell's sort: most files are in order already, and for those it only
 * looks */
static void sort(struct lyric_line *lines, int count)
{
    static const int gaps[] = { 1750, 701, 301, 132, 57, 23, 10, 4, 1 };

    for (unsigned g = 0; g < sizeof(gaps) / sizeof(gaps[0]); g++)
        for (int i = gaps[g]; i < count; i++)
            sink(lines, i, gaps[g]);
}

/* How long the singing of a line takes, and whether the file says so */
static int32_t sung_time(const struct lyrics *lyrics,
                         const struct lyric_line *line, bool *is_known)
{
    int32_t guess = line->length * CHARACTER_TIME;

    if (line->word_count > 0) {
        const struct lyric_word *last =
            &lyrics_words(lyrics, line)[line->word_count - 1];
        /* a broken file may have its words before their line */
        *is_known = last->start == line->length && last->time >= 0;
        if (*is_known)
            return last->time;
        guess = last->time;
    }
    *is_known = false;
    return guess > LINE_TIME_MIN ? guess : LINE_TIME_MIN;
}

/* Put a break before line `next` (or not, if there is no room) */
static void insert_break(struct lyrics *lyrics, int next, int32_t time)
{
    struct lyric_line pause = { .time = time, .kind = LINE_BREAK,
                                .stamp = NO_STAMP };

    if (!add_line(lyrics, pause))
        return;
    memmove(lyrics->lines, lyrics->lines + 1,
            next * sizeof(*lyrics->lines));
    lyrics->lines[next] = pause;
}

/* Is there one between this line and the next? */
static void find_break_after(struct lyrics *lyrics, int index)
{
    struct lyric_line *line = &lyrics->lines[index];
    int next = lyrics_next_sung(lyrics, index, 1);
    bool is_known;

    if (next < 0)
        return;
    if (line->kind == LINE_BLANK) {
        if (lyrics->lines[next].time - line->time >= BREAK_MIN) {
            line->kind = LINE_BREAK;
            if (line[1].kind == LINE_BREAK)
                line[1].kind = LINE_BLANK;      /* one is enough */
        }
        return;
    }
    int32_t end = line->time + sung_time(lyrics, line, &is_known);
    if (next == lyrics_following(lyrics, index) &&
        lyrics->lines[next].time - end >= (is_known ? BREAK_MIN
                                                    : GUESSED_BREAK_MIN))
        insert_break(lyrics, next, end);
}

static void find_breaks(struct lyrics *lyrics)
{
    /* from the end, so that what is inserted moves nothing yet to come */
    for (int i = lyrics->count - 1; i >= 0; i--)
        if (lyrics->lines[i].kind == LINE_SUNG ||
            lyrics->lines[i].kind == LINE_BLANK)
            find_break_after(lyrics, i);
    if (lyrics->count > 0 && lyrics->lines[0].kind == LINE_SUNG &&
        lyrics->lines[0].time >= BREAK_MIN)
        insert_break(lyrics, 0, 0);
}

/* What has the time of the sung line before it is sung with it */
static void find_second_lines(struct lyrics *lyrics)
{
    for (int i = 1; i < lyrics->count; i++) {
        struct lyric_line *line = &lyrics->lines[i];
        bool follows_sung = line[-1].kind == LINE_SUNG ||
                            line[-1].kind == LINE_SECOND;
        if (line->kind == LINE_SUNG && follows_sung &&
            line->time == line[-1].time)
            line->kind = LINE_SECOND;
    }
}

static void apply_offset(struct lyrics *lyrics)
{
    for (int i = 0; i < lyrics->count; i++) {
        int32_t time = lyrics->lines[i].time - lyrics->offset;
        lyrics->lines[i].time = time > 0 ? time : 0;
    }
}

void lyrics_finish(struct lyrics *lyrics, bool is_timed)
{
    bool was_full = lyrics->is_full;

    lyrics->is_timed = is_timed;
    reverse(lyrics->lines, lyrics->count);
    if (!is_timed)
        return;
    apply_offset(lyrics);
    sort(lyrics->lines, lyrics->count);
    find_second_lines(lyrics);
    find_breaks(lyrics);
    lyrics->is_full = was_full;         /* a break less is nothing missing */
}
