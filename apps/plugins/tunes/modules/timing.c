/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How long a module takes and when each of its positions starts. A module
 * doesn't say, so its rows are gone through as they will be played, minding
 * what changes the speed or the order. The few effects that change the tempo
 * bit by bit are left out: the time is then a little off. */
#include "module.h"

#define MAX_POSITIONS   256
#define MAX_ROWS        256
#define MAX_PLAYED      20000           /* rows, against endless loops */
#define DEFAULT_SPEED   6
#define DEFAULT_TEMPO   125
#define MAX_LOOP_MARKS  128             /* in a pattern; seldom more than 2 */
#define NONE            (-1)

/* What a row does to the time, from all its channels together */
struct row_effects {
    short speed, tempo;                 /* 0: as before */
    short jump, break_to;               /* NONE: no */
    int8_t delay;                       /* rows it lasts longer */
};

/* A pattern loop's start or end. Each channel has its own loops. */
struct loop_mark {
    uint8_t row, channel;
    uint8_t times;                      /* 0: starts here; else back so often */
};

struct walk {
    int position, row, speed, tempo;
    short loop_rows[UF_MAXCHAN];        /* NONE: the row of the end itself */
    uint8_t loops_left[UF_MAXCHAN];
    uint64_t time;                      /* 2^-20 s */
};

static struct row_effects effects[MAX_ROWS];
static struct loop_mark loop_marks[MAX_LOOP_MARKS];
static int loop_mark_count;
static int effects_position;            /* whose rows they are */
static long starts[MAX_POSITIONS];      /* ms */
static long length;

/* ---- the effects of a pattern's rows ---- */

/* Exy: 6x is a loop, Ex a delay. Sxy of other trackers: Bx and Ex. */
static void note_extended(struct row_effects *row, int channel, int value,
                          int loop_code)
{
    if (value >> 4 == loop_code && loop_mark_count < MAX_LOOP_MARKS)
        loop_marks[loop_mark_count++] = (struct loop_mark){
            .row = row - effects, .channel = channel, .times = value & 15,
        };
    else if (value >> 4 == 0xe)
        row->delay = value & 15;
}

static void note_speed_or_tempo(struct row_effects *row, int value)
{
    if (value >= module->bpmlimit)
        row->tempo = value;
    else if (value)
        row->speed = value;
}

static void note_effect(struct row_effects *row, int channel, int code)
{
    int value;

    switch (code) {
    case UNI_PTEFFECTB:
        row->jump = UniGetByte();
        break;
    case UNI_PTEFFECTD:
        row->break_to = UniGetByte();
        break;
    case UNI_PTEFFECTE:
        note_extended(row, channel, UniGetByte(), 0x6);
        break;
    case UNI_ITEFFECTS0:
        note_extended(row, channel, UniGetByte(), 0xb);
        break;
    case UNI_PTEFFECTF:
        note_speed_or_tempo(row, UniGetByte());
        break;
    case UNI_S3MEFFECTA:
        row->speed = UniGetByte();
        break;
    case UNI_S3MEFFECTT:
        value = UniGetByte();           /* once: MAX() takes it twice */
        row->tempo = MAX(value, 32);
        break;
    case UNI_MEDSPEED:
        row->tempo = UniGetWord();
        break;
    default:
        UniSkipOpcode();
        break;
    }
}

static void note_row(struct row_effects *row, int channel, UBYTE *data)
{
    int code;

    UniSetRow(data);
    while ((code = UniGetByte()))
        note_effect(row, channel, code);
}

/* A track is a list of rows, each with how often it repeats */
static void note_track(int channel, UBYTE *data, int rows)
{
    int row = 0;

    while (data && *data && row < rows) {
        for (int repeats = (*data >> 5) + 1; repeats > 0 && row < rows;
             repeats--)
            note_row(&effects[row++], channel, data);
        data += *data & 0x1f;
    }
}

static void read_effects(int position)
{
    if (position == effects_position)
        return;
    effects_position = position;
    for (int i = 0; i < MAX_ROWS; i++)
        effects[i] = (struct row_effects){ .jump = NONE, .break_to = NONE };
    loop_mark_count = 0;
    for (int i = 0; i < module->numchn; i++)
        note_track(i, module_track(position, i),
                   MIN(module_rows(position), MAX_ROWS));
}

/* ---- going through the song ---- */

static void go_to(struct walk *walk, int position, int row)
{
    walk->position = position;
    walk->row = row;
    memset(walk->loop_rows, 0, sizeof(walk->loop_rows));
    memset(walk->loops_left, 0, sizeof(walk->loops_left));
}

/* The row to go back to, or NONE */
static int pass_loop_mark(struct walk *walk, const struct loop_mark *mark)
{
    short *start = &walk->loop_rows[mark->channel];
    uint8_t *left = &walk->loops_left[mark->channel];

    if (mark->times == 0) {
        *start = mark->row;
        return NONE;
    }
    *left = *left ? *left - 1 : mark->times;
    if (*left == 0) {
        *start = NONE;
        return NONE;
    }
    if (*start == NONE)
        *start = mark->row;
    return *start;
}

/* true: the row went back */
static bool loop_back(struct walk *walk)
{
    int row = walk->row, back_to = NONE;

    for (int i = 0; i < loop_mark_count; i++)
        if (loop_marks[i].row == row) {
            int start = pass_loop_mark(walk, &loop_marks[i]);
            back_to = start == NONE ? back_to : start;
        }
    if (back_to == NONE)
        return false;
    walk->row = back_to;
    return true;
}

/* The player passes over a jump from a position's first row to itself */
static bool jumps(const struct walk *walk, const struct row_effects *row)
{
    return row->jump != NONE &&
           (row->jump != walk->position || walk->row > 0);
}

static void play_row(struct walk *walk)
{
    const struct row_effects *row = &effects[MIN(walk->row, MAX_ROWS - 1)];
    int break_to = MAX(row->break_to, 0);

    if (row->speed)
        walk->speed = row->speed;
    if (row->tempo)
        walk->tempo = row->tempo;
    /* a tick is 2.5 / tempo seconds */
    walk->time += (uint64_t)walk->speed * (1 + row->delay) * 2621440 /
                  walk->tempo;
    if (row->jump > walk->position)
        go_to(walk, row->jump, break_to);
    else if (jumps(walk, row) || row->break_to != NONE)
        go_to(walk, walk->position + 1, break_to);  /* never back */
    else if (!loop_back(walk) &&
             ++walk->row >= module_rows(walk->position))
        go_to(walk, walk->position + 1, 0);
}

static long milliseconds(const struct walk *walk)
{
    return walk->time * 1000 >> 20;
}

void timing_measure(void)
{
    struct walk walk = { .speed = module->sngspd ? module->sngspd
                                                 : DEFAULT_SPEED,
                         .tempo = module->bpm ? module->bpm
                                              : DEFAULT_TEMPO };
    int positions = MIN(module->numpos, MAX_POSITIONS);

    effects_position = NONE;
    for (int i = 0; i < MAX_POSITIONS; i++)
        starts[i] = NONE;
    for (int played = 0; played < MAX_PLAYED; played++) {
        if (walk.position >= positions || !module_rows(walk.position))
            break;
        if (starts[walk.position] == NONE)
            starts[walk.position] = milliseconds(&walk);
        read_effects(walk.position);
        play_row(&walk);
    }
    length = milliseconds(&walk);
}

long timing_length(void)
{
    return length;
}

long timing_start(int position)
{
    return position >= 0 && position < MAX_POSITIONS ? starts[position] : NONE;
}

int timing_position_at(long time)
{
    int found = 0;

    for (int i = 0; i < MIN(module->numpos, MAX_POSITIONS); i++)
        if (starts[i] != NONE && starts[i] <= time)
            found = i;
    return found;
}
