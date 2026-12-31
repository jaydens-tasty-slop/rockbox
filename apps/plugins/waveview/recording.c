/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "recording.h"
#include "lib/ui/ui_path.h"

/* Enough blocks for a true picture. More would keep the card busy for
 * minutes with a long recording: coming closer shows every sample. */
#define SHOWN_BLOCKS 32
#define WHOLE_BLOCKS 8

#define FURTHEST_SEEK 0x7fffffffu       /* lseek()'s offset has a sign */

struct recording recording;

static int file = -1;
static struct overview stretches[2], whole;
static int shown;                       /* which of the two shows */
static int loudest;
static uint8_t block[BLOCK_BYTES] MEM_ALIGN_ATTR;

/* ---- the file ---- */

static int read_file(void *context, uint32_t offset, void *buffer, int size)
{
    (void)context;
    rb->lseek(file, MIN(offset, FURTHEST_SEEK), SEEK_SET);
    if (offset > FURTHEST_SEEK)
        rb->lseek(file, offset - FURTHEST_SEEK, SEEK_CUR);
    return rb->read(file, buffer, size);
}

static struct wave_source source(void)
{
    return (struct wave_source){ .read_at = read_file,
                                 .size = recording.bytes };
}

bool recording_open(const char *path)
{
    rb->strlcpy(recording.path, path, sizeof(recording.path));
    recording.name = path_name(recording.path);
    recording.status = WAVE_IS_OTHER;
    file = rb->open(path, O_RDONLY);
    if (file < 0)
        return false;
    recording.bytes = rb->ffilesize(file);
    struct wave_source bytes = source();
    recording.status = wave_open(&recording.wave, &bytes);
    return recording.status == WAVE_OK;
}

void recording_close(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
}

/* ---- the columns ---- */

static void begin(struct overview *overview, const struct view *view,
                  int lanes, int most_blocks)
{
    overview->first = view->first;
    overview->scale = view->scale;
    overview->count = view->width;
    overview->lanes = lanes;
    overview->most_blocks = most_blocks;
}

void recording_fit(int columns)
{
    struct view view;

    view_reset(&view, &recording.wave, columns);
    begin(&whole, &view, 1, WHOLE_BLOCKS);
    overview_carry_over(&whole, NULL, NULL);
    stretches[shown] = whole;
}

void recording_show(const struct view *view, int lanes)
{
    const struct overview *before = &stretches[shown];

    if (before->first == view->first && before->scale == view->scale &&
        before->lanes == lanes && before->most_blocks == SHOWN_BLOCKS)
        return;
    shown = !shown;
    begin(&stretches[shown], view, lanes, SHOWN_BLOCKS);
    overview_carry_over(&stretches[shown], before, &whole);
}

/* What shows large goes first, then both get better in turn */
static bool is_whole_next(void)
{
    return overview_known(&whole, &recording.wave) <
           overview_known(&stretches[shown], &recording.wave);
}

static void note_loudest(const struct changes *changes)
{
    const struct overview *overview = &stretches[shown];

    for (int i = changes->first; i <= changes->last; i++)
        loudest = MAX(loudest, column_peak(&overview->columns[i],
                                           overview->lanes));
}

int recording_loudest(void)
{
    return loudest;
}

bool recording_read(int ticks, struct news *news)
{
    long end = *rb->current_tick + ticks;
    struct wave_source bytes = source();
    struct changes changes;

    news->shown = (struct changes){ OVERVIEW_COLUMNS, -1 };
    news->whole = false;
    do {
        bool is_whole = is_whole_next();
        if (!overview_step(is_whole ? &whole : &stretches[shown],
                           &recording.wave, &bytes, block, &changes))
            return false;
        if (is_whole)
            news->whole = true;
        else {
            note_loudest(&changes);
            news->shown.first = MIN(news->shown.first, changes.first);
            news->shown.last = MAX(news->shown.last, changes.last);
        }
    } while (TIME_BEFORE(*rb->current_tick, end));
    return true;
}

const struct overview *recording_shown(void)
{
    return &stretches[shown];
}

const struct overview *recording_whole(void)
{
    return &whole;
}
