/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the synthesizer needs around it: its shared state, memory, and
 * reading a card's sound files. */
#include "midi.h"

#define ALIGNMENT 8

int chVol[16] IBSS_ATTR;
int chPan[16] IBSS_ATTR;
int chPat[16] IBSS_ATTR;
int chPW[16] IBSS_ATTR;
int chPBDepth[16] IBSS_ATTR;
int chPBNoteOffset[16] IBSS_ATTR;
int chPBFractBend[16] IBSS_ATTR;
unsigned char chLastCtrlMSB[16];
unsigned char chLastCtrlLSB[16];
struct GPatch *patchSet[128];
struct GPatch *drumSet[128];
struct SynthObject voices[MOST_VOICES] IBSS_ATTR;
struct MIDIfile *mf;
int sample_rate IBSS_ATTR;
int max_voices IBSS_ATTR = MOST_VOICES;
int number_of_samples IBSS_ATTR;
int playing_time IBSS_ATTR;
int samples_this_second IBSS_ATTR;
long bpm;

/* ---- memory ---- */

static char *first, *next, *end, *last;

void memory_start(void *memory, size_t size)
{
    ALIGN_BUFFER(memory, size, ALIGNMENT);
    first = memory;
    last = first + (size & ~(size_t)(ALIGNMENT - 1));
    memory_empty();
}

void memory_empty(void)
{
    next = first;
    end = last;
}

size_t memory_left(void)
{
    return end - next;
}

static size_t round_up(size_t size)
{
    return (size + ALIGNMENT - 1) & ~(size_t)(ALIGNMENT - 1);
}

void *memory_take(size_t size)
{
    void *taken = next;

    if (size > memory_left() || round_up(size) > memory_left())
        return NULL;
    next += round_up(size);
    return taken;
}

void *memory_mark(void)
{
    return next;
}

void memory_back_to(void *mark)
{
    next = mark;
}

void *memory_take_end(size_t size)
{
    if (size > memory_left() || round_up(size) > memory_left())
        return NULL;
    end -= round_up(size);
    return end;
}

void *my_malloc(int size)
{
    return size < 0 ? NULL : memory_take(size);
}

/* ---- the card's sound files ---- */

unsigned char readChar(int file)
{
    unsigned char byte = 0;

    rb->read(file, &byte, 1);
    return byte;
}

/* A size that a damaged file makes up is larger than what is left of it */
void *readData(int file, int length)
{
    off_t left = rb->ffilesize(file) - rb->lseek(file, 0, SEEK_CUR);
    void *data = length < 0 || length > left ? NULL : my_malloc(length);

    if (data && rb->read(file, data, length) != length)
        return NULL;
    return data;
}

int eof(int file)
{
    return rb->lseek(file, 0, SEEK_CUR) >= rb->ffilesize(file);
}

int midi_debug(const char *format, ...)
{
    (void)format;
    return 0;
}
